#include <Arduino.h>
#include <atomic>
#include <string.h>
#include <esp_timer.h>
#include <BLE2902.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include "config.h"
#include "ble_contract.h"
#include "ble_sender.h"
#include "relays.h"

static BLECharacteristic* tx_characteristic = nullptr;
static std::atomic<bool> connected(false);

class SenderNotifyCallbacks : public BLECharacteristicCallbacks {
  void onStatus(BLECharacteristic*, Status status, uint32_t code) override {
    static uint32_t successful_notifies = 0;
    static uint32_t failed_notifies = 0;

    if (status == SUCCESS_NOTIFY) {
      successful_notifies++;
      if (successful_notifies % 25 == 1) {
        LOGF("[BLE] notify accepted count=%lu\n",
                      static_cast<unsigned long>(successful_notifies));
      }
      return;
    }

    failed_notifies++;
    if (failed_notifies == 1 || failed_notifies % 25 == 0) {
      LOGF("[BLE] notify status=%d code=%lu failures=%lu\n",
                    static_cast<int>(status), static_cast<unsigned long>(code),
                    static_cast<unsigned long>(failed_notifies));
    }
  }
};

class SenderServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer*) override {
    connected.store(true);
    LOGF("[BLE] central connected\n");
  }

  void onDisconnect(BLEServer*) override {
    connected.store(false);
    LOGF("[BLE] central disconnected; advertising again\n");
    BLEDevice::startAdvertising();
  }
};

// Commands from the desk node (central): "R1=1", "ALL=0", ... (see ble_contract.h)
class CommandCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* characteristic) override {
    const auto value = characteristic->getValue();
    relays_apply_command(value.c_str(), value.length(), "BLE");
  }
};

void ble_sender_begin() {
  BLEDevice::init(BLE_SENSOR_NAME);

  BLEServer* server = BLEDevice::createServer();
  server->setCallbacks(new SenderServerCallbacks());

  BLEService* service = server->createService(BLE_SENSOR_SERVICE_UUID);
  tx_characteristic = service->createCharacteristic(
      BLE_SENSOR_NOTIFY_UUID,
      BLECharacteristic::PROPERTY_NOTIFY);
  tx_characteristic->setCallbacks(new SenderNotifyCallbacks());
  tx_characteristic->addDescriptor(new BLE2902());
  BLECharacteristic* command_characteristic = service->createCharacteristic(
      BLE_SENSOR_COMMAND_UUID,
      BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  command_characteristic->setCallbacks(new CommandCallbacks());
  service->start();

  BLEAdvertising* advertising = BLEDevice::getAdvertising();
  advertising->addServiceUUID(BLE_SENSOR_SERVICE_UUID);
  advertising->setScanResponse(true);
  advertising->start();
}

void ble_sender_send(const char* line, const char* sample_id, uint32_t seq) {
  static bool logged_disconnected = false;
  static uint32_t tx_count = 0;
  if (!connected.load()) {
    if (!logged_disconnected) {
      LOGF("[BLE] send skipped: not connected\n");
      logged_disconnected = true;
    }
    return;
  }
  logged_disconnected = false;
  if (!tx_characteristic || !line) return;

  LOGF("[MEASURE] {\"event_type\":\"ble_tx\",\"sample_id\":\"%s\",\"seq\":%lu,"
       "\"tx_count\":%lu,\"timestamp\":%lld,\"unit\":\"us\"}\n",
       sample_id, static_cast<unsigned long>(seq), static_cast<unsigned long>(++tx_count),
       static_cast<long long>(esp_timer_get_time()));
  const size_t length = strlen(line);
  for (size_t offset = 0; offset < length && connected.load();) {
    uint8_t chunk[BLE_NOTIFY_CHUNK_BYTES];
    size_t chunk_length = length - offset;
    if (chunk_length > BLE_NOTIFY_CHUNK_BYTES) {
      chunk_length = BLE_NOTIFY_CHUNK_BYTES;
    }
    memcpy(chunk, line + offset, chunk_length);
    tx_characteristic->setValue(chunk, chunk_length);
    tx_characteristic->notify();
    offset += chunk_length;
    if (offset < length) vTaskDelay(pdMS_TO_TICKS(10));
  }
}
