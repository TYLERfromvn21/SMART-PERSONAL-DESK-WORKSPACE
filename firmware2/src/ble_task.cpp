#include <Arduino.h>
#include <BLEAdvertisedDevice.h>
#include <BLEClient.h>
#include <BLEDevice.h>
#include <BLEScan.h>
#include <BLERemoteCharacteristic.h>
#include <BLERemoteService.h>
#include <BLEUtils.h>
#include <esp_arduino_version.h>
#include <esp_timer.h>
#include <atomic>
#include <math.h>
#include <string>
#include <utility>
#include <string.h>
#include "global.h"
#include "tasks.h"

static constexpr size_t BLE_LINE_SIZE = 192;
static constexpr uint32_t BLE_SCAN_SECONDS = 4;

struct BleLine {
  char text[BLE_LINE_SIZE];
  uint32_t received_ms;
};

static QueueHandle_t ble_line_queue = nullptr;
static portMUX_TYPE line_mux = portMUX_INITIALIZER_UNLOCKED;
static char line_fragment[BLE_LINE_SIZE];
static size_t line_fragment_size = 0;
static bool dropping_oversized_line = false;
static uint32_t dropped_line_count = 0;
static uint32_t oversized_line_count = 0;
static bool have_seq = false;
static uint32_t last_seq = 0, rx_count = 0, lost_count = 0;
static uint32_t observed_rx = 0;
static uint32_t receiver_id = 0;
static std::atomic<uint32_t> active_link{0};
static char last_sample_id[34] = {};

// Arduino-ESP32 core 2.x uses std::string / esp_ble_addr_type_t, core 3.x uses String / uint8_t:
// take the types from the library so this file builds with both.
using BleAddressString = decltype(std::declval<BLEAdvertisedDevice&>().getAddress().toString());
using BleAddressType = decltype(std::declval<BLEAdvertisedDevice&>().getAddressType());
static BleAddressString peer_address;
static bool peer_found = false;
static BleAddressType peer_address_type{};
static BLERemoteCharacteristic* command_characteristic = nullptr;   // nullptr = peer has no command characteristic

static void record_dropped_line(bool oversized) {
  portENTER_CRITICAL(&line_mux);
  if (oversized) oversized_line_count++;
  else dropped_line_count++;
  portEXIT_CRITICAL(&line_mux);
}

static void reset_line_assembler() {
  portENTER_CRITICAL(&line_mux);
  line_fragment_size = 0;
  dropping_oversized_line = false;
  portEXIT_CRITICAL(&line_mux);
}

static void take_line_errors(uint32_t& dropped, uint32_t& oversized) {
  portENTER_CRITICAL(&line_mux);
  dropped = dropped_line_count;
  oversized = oversized_line_count;
  dropped_line_count = 0;
  oversized_line_count = 0;
  portEXIT_CRITICAL(&line_mux);
}

static void on_sensor_notification(
    BLERemoteCharacteristic* characteristic,
    uint8_t* data,
    size_t length,
    bool is_notify) {
  (void)characteristic;
  (void)is_notify;

  for (size_t i = 0; i < length; i++) {
    BleLine completed{};
    bool has_completed_line = false;
    bool oversized = false;

    portENTER_CRITICAL(&line_mux);
    const char byte = static_cast<char>(data[i]);
    if (byte == '\n') {
      if (dropping_oversized_line) {
        oversized = true;
      } else if (line_fragment_size > 0) {
        memcpy(completed.text, line_fragment, line_fragment_size);
        completed.text[line_fragment_size] = '\0';
        has_completed_line = true;
      }
      line_fragment_size = 0;
      dropping_oversized_line = false;
    } else if (byte != '\r' && !dropping_oversized_line) {
      if (line_fragment_size >= sizeof(line_fragment) - 1) {
        line_fragment_size = 0;
        dropping_oversized_line = true;
      } else {
        line_fragment[line_fragment_size++] = byte;
      }
    }
    portEXIT_CRITICAL(&line_mux);

    if (oversized) record_dropped_line(true);
    if (has_completed_line) {
      completed.received_ms = millis();
      if (xQueueSend(ble_line_queue, &completed, 0) != pdTRUE)
        record_dropped_line(false);
    }
  }
}

static bool read_nullable_number(JsonVariantConst value, float& number, bool& has_value) {
  if (value.isNull()) {
    has_value = false;
    return true;
  }
  if (!value.is<float>()) return false;
  number = value.as<float>();
  if (!isfinite(number)) return false;
  has_value = true;
  return true;
}

static bool read_motion(JsonVariantConst value, bool& motion) {
  if (value.is<bool>()) {
    motion = value.as<bool>();
    return true;
  }
  if (!value.is<float>()) return false;
  const float numeric_motion = value.as<float>();
  if (numeric_motion != 0.0f && numeric_motion != 1.0f) return false;
  motion = numeric_motion == 1.0f;
  return true;
}

static void process_sensor_line(const BleLine& line) {
  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, line.text);
  if (error) {
    LOGF("[BLE] invalid JSON: %s\n", error.c_str());
    return;
  }
  if (!doc.is<JsonObject>()) {
    LOGF("[BLE] ignored non-object sensor message\n");
    return;
  }

  JsonObjectConst object = doc.as<JsonObjectConst>();
  if (object["seq"].isUnbound() ||
      !object["seq"].is<uint32_t>() ||
      object["distance_cm"].isUnbound() ||
      object["motion"].isUnbound() ||
      object["temperature_c"].isUnbound() ||
      object["humidity_pct"].isUnbound() ||
      object["light_pct"].isUnbound()) {
    LOGF("[BLE] ignored sensor message with missing/invalid required fields\n");
    return;
  }

  float distance = 0.0f;
  float temperature = 0.0f;
  float humidity = 0.0f;
  float light = 0.0f;
  bool has_distance = false;
  bool has_temperature = false;
  bool has_humidity = false;
  bool has_light = false;
  bool motion = false;
  if (!read_nullable_number(object["distance_cm"], distance, has_distance) ||
      !read_nullable_number(object["temperature_c"], temperature, has_temperature) ||
      !read_nullable_number(object["humidity_pct"], humidity, has_humidity) ||
      !read_nullable_number(object["light_pct"], light, has_light) ||
      !read_motion(object["motion"], motion) ||
      (has_light && (light < 0.0f || light > 100.0f))) {
    LOGF("[BLE] ignored sensor message with invalid field value\n");
    return;
  }

  // Older sensor firmware may omit the Sensor Node's virtual relay bitmask.
  int16_t relays = -1;
  JsonVariantConst relays_value = object["relays"];
  if (!relays_value.isUnbound() && !relays_value.isNull()) {
    if (!relays_value.is<int>() || relays_value.as<int>() < 0 ||
        relays_value.as<int>() >= (1 << BLE_REMOTE_RELAYS)) {
      LOGF("[BLE] ignored sensor message with invalid relays field\n");
      return;
    }
    relays = static_cast<int16_t>(relays_value.as<int>());
  }

  const bool distance_in_range = has_distance && distance >= 0.0f && distance <= MAX_DIST_CM;
  const float ai_distance = distance_in_range ? distance : MAX_DIST_CM;
  const uint32_t seq = object["seq"].as<uint32_t>();
  const char* sample_id = object["sample_id"].as<const char*>();
  if (!sample_id || strlen(sample_id) != 33 || sample_id[16] != '-' ||
      strspn(sample_id, "0123456789abcdef") != 16 ||
      strspn(sample_id + 17, "0123456789abcdef") != 16 ||
      strtoul(sample_id + 25, nullptr, 16) != seq) {
    sample_id = "";
  }
  const bool new_sender = strncmp(sample_id, last_sample_id, 16) != 0;
  const uint32_t link = active_link.load();
  LOGF("[MEASURE] {\"event_type\":\"ble_rx\",\"sample_id\":\"%s\",\"seq\":%lu,"
       "\"receiver_id\":\"%08lx\",\"link_id\":%lu,\"rx_count\":%lu,"
       "\"timestamp\":%lld,\"unit\":\"us\"}\n",
       sample_id, static_cast<unsigned long>(seq), static_cast<unsigned long>(receiver_id),
       static_cast<unsigned long>(link), static_cast<unsigned long>(++observed_rx),
       static_cast<long long>(esp_timer_get_time()));
  if (have_seq && !new_sender && seq == last_seq) return;

  STATE_LOCK();
  g_state.distance = distance_in_range ? distance : -1.0f;
  g_state.motion = motion;
  g_state.temperature = has_temperature ? temperature : NAN;
  g_state.humidity = has_humidity ? humidity : NAN;
  g_state.light = has_light ? static_cast<int>(lroundf(light)) : -1;
  g_state.remote_relays = relays;
  strcpy(g_state.sample_id, sample_id);
  STATE_UNLOCK();

  const uint32_t delta = seq - last_seq;
  if (have_seq && !new_sender && delta < 0x80000000u) lost_count += delta - 1;
  else if (have_seq) rx_count = lost_count = 0;
  have_seq = true;
  last_seq = seq;
  strcpy(last_sample_id, sample_id);
  if (++rx_count % 25 == 1) {
    LOGF("[BLE] seq=%lu rx=%lu lost=%lu dist=%.1f motion=%d\n",
         static_cast<unsigned long>(seq), static_cast<unsigned long>(rx_count),
         static_cast<unsigned long>(lost_count), distance_in_range ? distance : -1.0f, motion ? 1 : 0);
  }
  AiSample sample{ai_distance, static_cast<uint8_t>(motion ? 1 : 0), seq, line.received_ms};
  if (xQueueSend(g_sample_queue, &sample, 0) != pdTRUE)
    LOGF("[BLE] AI sample queue full; dropping sample\n");
}

class SensorScanCallbacks : public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice advertised_device) override {
    if (!advertised_device.haveName() ||
        advertised_device.getName() != BLE_SENSOR_NAME ||
        !advertised_device.isAdvertisingService(BLEUUID(BLE_SENSOR_SERVICE_UUID))) return;
    peer_address = advertised_device.getAddress().toString();
    peer_address_type = advertised_device.getAddressType();
    peer_found = true;
  }
};

class SensorClientCallbacks : public BLEClientCallbacks {
  void onConnect(BLEClient* client) override {
    (void)client;
    LOGF("[BLE] connected to sensor\n");
  }

  void onDisconnect(BLEClient* client) override {
    (void)client;
    const uint32_t link = active_link.exchange(0);
    if (link) {
      LOGF("[MEASURE] {\"event_type\":\"ble_disconnect\",\"receiver_id\":\"%08lx\","
           "\"link_id\":%lu,\"timestamp\":%lld,\"unit\":\"us\"}\n",
           static_cast<unsigned long>(receiver_id), static_cast<unsigned long>(link),
           static_cast<long long>(esp_timer_get_time()));
    }
    LOGF("[BLE] sensor disconnected\n");
  }
};

void ble_task(void* pv) {
  (void)pv;
  receiver_id = esp_random();
  uint32_t next_link = 0;
  ble_line_queue = xQueueCreate(8, sizeof(BleLine));
  if (!ble_line_queue) {
    LOGF("[BLE] failed to create notification queue\n");
    vTaskDelete(nullptr);
    return;
  }

  BLEDevice::init("");
  BLEScan* scanner = BLEDevice::getScan();
  if (!scanner) {
    LOGF("[BLE] failed to initialize scanner\n");
    vTaskDelete(nullptr);
    return;
  }
  SensorScanCallbacks scan_callbacks;
  scanner->setAdvertisedDeviceCallbacks(&scan_callbacks, false);
  scanner->setActiveScan(true);
  scanner->setInterval(100);
  scanner->setWindow(80);

  BLEClient* client = BLEDevice::createClient();
  if (!client) {
    LOGF("[BLE] failed to create client\n");
    vTaskDelete(nullptr);
    return;
  }
  SensorClientCallbacks client_callbacks;
  client->setClientCallbacks(&client_callbacks);

  uint32_t last_counter_ms = millis() - 5000u;
  for (;;) {
    if (millis() - last_counter_ms >= 5000u) {
      last_counter_ms = millis();
      LOGF("[MEASURE] {\"event_type\":\"ble_rx_counter\",\"receiver_id\":\"%08lx\","
           "\"rx_count\":%lu,\"timestamp\":%lld,\"unit\":\"us\"}\n",
           static_cast<unsigned long>(receiver_id), static_cast<unsigned long>(observed_rx),
           static_cast<long long>(esp_timer_get_time()));
    }
    if (!client->isConnected()) {
      STATE_LOCK();
      g_state.ble_ok = false;
      g_state.remote_relays = -1;
      g_state.distance = -1.0f;
      g_state.sample_id[0] = '\0';
      g_state.motion = false;
      g_state.temperature = NAN;
      g_state.humidity = NAN;
      g_state.light = -1;
      g_state.present = false;
      g_state.posture = POSTURE_UNKNOWN;
      g_state.posture_conf = 0;
      STATE_UNLOCK();
      have_seq = false;
      rx_count = lost_count = 0;
      xQueueReset(g_sample_queue);
      command_characteristic = nullptr;
      xQueueReset(g_ble_cmd_queue);   // drop commands issued while the link was down
      reset_line_assembler();
      xQueueReset(ble_line_queue);
      peer_address = BleAddressString();
      peer_found = false;
      scanner->clearResults();
      LOGF("[BLE] scanning for %s\n", BLE_SENSOR_NAME);
      scanner->start(BLE_SCAN_SECONDS, false);

      if (!peer_found) {
        LOGF("[BLE] sensor not found; retrying\n");
        vTaskDelay(pdMS_TO_TICKS(1000));
        continue;
      }

      if (!client->connect(BLEAddress(peer_address), peer_address_type)) {
        LOGF("[BLE] connection failed; retrying\n");
        if (client->isConnected()) client->disconnect();
        vTaskDelay(pdMS_TO_TICKS(1000));
        continue;
      }

      BLERemoteService* service = client->getService(BLEUUID(BLE_SENSOR_SERVICE_UUID));
      BLERemoteCharacteristic* notify_characteristic =
          service ? service->getCharacteristic(BLEUUID(BLE_SENSOR_NOTIFY_UUID)) : nullptr;
      if (!notify_characteristic || !notify_characteristic->canNotify()) {
        LOGF("[BLE] notify characteristic unavailable\n");
        client->disconnect();
        vTaskDelay(pdMS_TO_TICKS(1000));
        continue;
      }
      active_link.store(++next_link);
      notify_characteristic->registerForNotify(on_sensor_notification);
      LOGF("[BLE] subscribed to sensor notifications\n");

      BLERemoteCharacteristic* command = service->getCharacteristic(BLEUUID(BLE_SENSOR_COMMAND_UUID));
      if (command && (command->canWrite() || command->canWriteNoResponse())) {
        command_characteristic = command;
        LOGF("[BLE] relay command characteristic found\n");
      } else {
        LOGF("[BLE] sensor has no relay command characteristic (old firmware?)\n");
      }
      STATE_LOCK();
      g_state.ble_ok = true;
      STATE_UNLOCK();
    }

    BleCommand command;
    while (xQueueReceive(g_ble_cmd_queue, &command, 0) == pdTRUE) {
      if (!command_characteristic) {
        LOGF("[BLE] dropped command %s: no command characteristic\n", command.text);
        continue;
      }
      const bool with_response = command_characteristic->canWrite();
      auto* data = reinterpret_cast<uint8_t*>(command.text);
      const size_t length = strlen(command.text);
#if ESP_ARDUINO_VERSION_MAJOR >= 3
      const bool sent = command_characteristic->writeValue(
          data, length, with_response);
      LOGF("[BLE] command %s %s\n", command.text, sent ? "sent" : "FAILED");
#else
      command_characteristic->writeValue(data, length, with_response);
      LOGF("[BLE] requested write for command %s\n", command.text);
#endif
    }

    BleLine line;
    if (xQueueReceive(ble_line_queue, &line, pdMS_TO_TICKS(50)) == pdTRUE)
      process_sensor_line(line);

    uint32_t dropped = 0;
    uint32_t oversized = 0;
    take_line_errors(dropped, oversized);
    if (dropped || oversized)
      LOGF("[BLE] dropped lines: %lu (oversized: %lu)\n",
           static_cast<unsigned long>(dropped), static_cast<unsigned long>(oversized));
  }
}
