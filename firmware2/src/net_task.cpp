// WiFi and MQTT to CoreIOT for telemetry, RPC (remote control), and OTA
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include "global.h"
#include "control.h"
#include "ota.h"
#include "tasks.h"

static WiFiClient   wifiClient;
static PubSubClient mqtt(wifiClient);

#define STARTS(t, lit) (strncmp((t), (lit), sizeof(lit) - 1) == 0)

static void publish_doc(const char* topic, JsonDocument& d) {
  String out; serializeJson(d, out);
  mqtt.publish(topic, out.c_str());
}

static bool to_bool(JsonVariantConst v) {
  if (v.is<bool>()) return v.as<bool>();
  if (v.is<int>()) return v.as<int>() != 0;
  if (v.is<const char*>()) {
    const char* s = v.as<const char*>();
    return s && (!strcasecmp(s, "true") || !strcmp(s, "1") || !strcasecmp(s, "on"));
  }
  return false;
}

static uint32_t c8(int v) { return (uint32_t)constrain(v, 0, 255); }

// ---------------- RPC ----------------
static void handle_rpc(const char* reqId, const uint8_t* payload, unsigned len) {
  JsonDocument doc;
  if (deserializeJson(doc, payload, len)) return;
  const char* method = doc["method"].as<const char*>();
  if (!method) return;
  JsonVariantConst p = doc["params"];
  JsonDocument res;
  LOGF("[RPC] %s\n", method);

  if (!strcmp(method, "setFan")) {
    if (p.isNull()) res["error"] = "params required";
    else ctrl_set_fan(to_bool(p));
  }
  else if (!strcmp(method, "setFanAuto"))   { ctrl_set_fan_auto(to_bool(p)); }
  else if (!strcmp(method, "resetPomodoro")){ ctrl_reset_pomodoro(); }
  else if (!strcmp(method, "setPomodoro")) {
    if (p.isNull()) res["error"] = "params required";
    else ctrl_set_pomodoro_min(p.as<int>());
  }
  else if (!strcmp(method, "showMessage")) {
    const char* txt = p["text"].as<const char*>();
    int secs = p["secs"] | 10;
    if (!txt && p.is<const char*>()) txt = p.as<const char*>();
    ctrl_show_message(txt, secs);
  }
  else if (!strcmp(method, "setRgb")) {
    if (p.is<const char*>()) {
      const char* s = p.as<const char*>();
      if (!strcasecmp(s, "auto")) ctrl_set_rgb_auto();
      else ctrl_set_rgb((uint32_t)strtoul(s[0] == '#' ? s + 1 : s, nullptr, 16) & 0xFFFFFF);
    } else if (p["r"].is<int>()) {
      ctrl_set_rgb((c8(p["r"].as<int>()) << 16) | (c8(p["g"].as<int>()) << 8) | c8(p["b"].as<int>()));
    }
  }
  // Virtual relays on the Sensor Node over BLE: setRelay1..4(bool), setRelay({"channel":1,"state":true}), allOff
  else if (!strncmp(method, "setRelay", 8) && method[8] >= '1' && method[8] <= '9' && !method[9]) {
    if (!ctrl_set_remote_relay(method[8] - '0', to_bool(p))) res["error"] = "BLE link down or bad channel";
  }
  else if (!strcmp(method, "setRelay")) {
    if (!ctrl_set_remote_relay(p["channel"] | 0, to_bool(p["state"]))) res["error"] = "BLE link down or bad channel";
  }
  else if (!strcmp(method, "allOff")) {
    if (!ctrl_set_all_remote_relays(false)) res["error"] = "BLE link down";
  }
  else if (!strcmp(method, "getState")) { /* Return the state below. */ }
  else { res["error"] = "unknown method"; }

  state_to_json(state_snapshot(), res);
  char topic[64];
  snprintf(topic, sizeof(topic), "v1/devices/me/rpc/response/%s", reqId);
  publish_doc(topic, res);
}

// ---------------- Attributes (OTA metadata) ----------------
static void handle_attr(const uint8_t* payload, unsigned len) {
  JsonDocument doc;
  if (deserializeJson(doc, payload, len)) return;
  JsonObjectConst obj = doc.as<JsonObjectConst>();
  if (obj["shared"].is<JsonObjectConst>()) obj = obj["shared"].as<JsonObjectConst>();
  ota_on_attributes(mqtt, obj);
}

static void on_mqtt(char* topic, uint8_t* payload, unsigned int len) {
  if (STARTS(topic, "v1/devices/me/rpc/request/"))               handle_rpc(topic + 26, payload, len);
  else if (STARTS(topic, "v2/fw/response/"))                     ota_on_chunk(mqtt, topic, payload, len);
  else if (!strcmp(topic, "v1/devices/me/attributes") ||
           STARTS(topic, "v1/devices/me/attributes/response/"))  handle_attr(payload, len);
}

static bool cloud_connect() {
  String cid = "smartdesk-" + String((uint32_t)ESP.getEfuseMac(), HEX);
  LOGF("[MQTT] connecting %s ...\n", COREIOT_HOST);
  if (!mqtt.connect(cid.c_str(), COREIOT_TOKEN, nullptr)) {
    LOGF("[MQTT] failed rc=%d\n", mqtt.state());
    return false;
  }

  ota_reset();

  mqtt.subscribe("v1/devices/me/rpc/request/+");
  mqtt.subscribe("v1/devices/me/attributes");
  mqtt.subscribe("v1/devices/me/attributes/response/+");
  mqtt.subscribe("v2/fw/response/+/chunk/+");

  JsonDocument attr;
  attr["ip"] = WiFi.localIP().toString();
  publish_doc("v1/devices/me/attributes", attr);

  ota_on_boot(mqtt);
  mqtt.publish("v1/devices/me/attributes/request/1",
               "{\"sharedKeys\":\"fw_title,fw_version,fw_size,fw_checksum,fw_checksum_algorithm\"}");
  LOGF("[MQTT] connected\n");
  return true;
}

void net_task(void* pv) {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  mqtt.setServer(COREIOT_HOST, COREIOT_PORT);
  if (!mqtt.setBufferSize(OTA_CHUNK_SIZE + 512)) LOGF("[MQTT] setBufferSize failed (out of heap?)\n");
  mqtt.setKeepAlive(30);
  mqtt.setCallback(on_mqtt);

  uint32_t lastTele = 0, lastTry = 0;
  for (;;) {
    bool wifiOk  = (WiFi.status() == WL_CONNECTED);
    int  rssi    = wifiOk ? WiFi.RSSI() : 0;
    bool cloudOk = wifiOk && mqtt.connected();
    STATE_LOCK();
    g_state.wifi_ok  = wifiOk;
    g_state.rssi     = rssi;
    g_state.cloud_ok = cloudOk;
    STATE_UNLOCK();

    if (wifiOk) {
      if (!mqtt.connected()) {
        if (lastTry == 0 || millis() - lastTry > 5000) { lastTry = millis(); cloud_connect(); }
      } else {
        mqtt.loop();
        ota_tick(mqtt);
        if (!ota_active() && millis() - lastTele >= TELEMETRY_MS) {
          lastTele = millis();
          JsonDocument d;
          state_to_json(state_snapshot(), d);
          publish_doc("v1/devices/me/telemetry", d);
        }
      }
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}
