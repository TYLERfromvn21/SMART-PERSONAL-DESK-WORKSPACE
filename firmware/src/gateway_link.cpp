// WiFi + MQTT link to the local IoT Gateway (Mosquitto on the PC). Only built with -D ACTUATOR_WIFI.
#ifdef ACTUATOR_WIFI
#include <WiFi.h>
#include <PubSubClient.h>
#include "global.h"
#include "node_config.h"
#include "node_payload.h"
#include "relays.h"
#include "gateway_link.h"

static WiFiClient   wifi_client;
static PubSubClient mqtt(wifi_client);

static void on_message(char* topic, uint8_t* payload, unsigned int length) {
  if (strcmp(topic, NODE_TOPIC_CMD) == 0)
    relays_apply_command(reinterpret_cast<const char*>(payload), length, "MQTT");
}

static bool broker_connect() {
  const String client_id = "desk-actuator-" + String(static_cast<uint32_t>(ESP.getEfuseMac()), HEX);
  LOGF("[MQTT] connecting to gateway broker %s:%d ...\n", LOCAL_MQTT_HOST, LOCAL_MQTT_PORT);
  if (!mqtt.connect(client_id.c_str(), nullptr, nullptr, NODE_TOPIC_STATUS, 1, true, "offline")) {
    LOGF("[MQTT] failed rc=%d\n", mqtt.state());
    return false;
  }
  mqtt.publish(NODE_TOPIC_STATUS, "online", true);
  mqtt.subscribe(NODE_TOPIC_CMD, 1);
  LOGF("[MQTT] connected, listening on %s\n", NODE_TOPIC_CMD);
  return true;
}

void gateway_link_task(void* pv) {
  (void)pv;
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  mqtt.setServer(LOCAL_MQTT_HOST, LOCAL_MQTT_PORT);
  mqtt.setCallback(on_message);
  mqtt.setKeepAlive(15);
  mqtt.setBufferSize(384);

  bool wifi_was_up = false;
  uint32_t last_try = 0;
  uint32_t last_publish = 0;
  uint32_t published_version = UINT32_MAX;
  uint32_t seq = 0;
  for (;;) {
    const bool wifi_up = WiFi.status() == WL_CONNECTED;
    if (wifi_up != wifi_was_up) {
      wifi_was_up = wifi_up;
      if (wifi_up) LOGF("[WIFI] connected, IP %s\n", WiFi.localIP().toString().c_str());
      else LOGF("[WIFI] disconnected\n");
      STATE_LOCK();
      g_state.wifi_ok = wifi_up;
      STATE_UNLOCK();
    }

    if (wifi_up) {
      if (!mqtt.connected()) {
        if (last_try == 0 || millis() - last_try > 5000) {
          last_try = millis();
          if (broker_connect()) published_version = UINT32_MAX;   // publish the current state right away
        }
      } else {
        mqtt.loop();
        const uint32_t version = relays_version();
        if (version != published_version || millis() - last_publish >= NODE_MQTT_PUBLISH_MS) {
          char payload[160];
          if (node_payload_build(payload, sizeof(payload), seq++, false) &&
              mqtt.publish(NODE_TOPIC_TELEMETRY, payload)) {
            published_version = version;
            last_publish = millis();
          }
        }
      }
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}
#endif  // ACTUATOR_WIFI
