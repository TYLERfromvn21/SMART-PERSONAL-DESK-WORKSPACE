#include <Update.h>
#include <Preferences.h>
#include "global.h"
#include "ota.h"

static bool     s_active = false;
static uint32_t s_size = 0, s_received = 0, s_chunk = 0, s_lastMs = 0;
static uint32_t s_startMs = 0;
static int      s_reqId = 0;

bool ota_active() { return s_active; }

void ota_reset() {
  if (!s_active) return;
  Update.abort();
  s_active = false;
  LOGF("[OTA] stale session dropped\n");
}

static void publish_json(PubSubClient& m, JsonDocument& d) {
  String out; serializeJson(d, out);
  m.publish("v1/devices/me/telemetry", out.c_str());
}

static void send_state(PubSubClient& m, const char* st) {
  JsonDocument d; d["fw_state"] = st;
  publish_json(m, d);
  LOGF("[OTA] state = %s\n", st);
}

static void request_chunk(PubSubClient& m) {
  char topic[64], pl[12];
  snprintf(topic, sizeof(topic), "v2/fw/request/%d/chunk/%u", s_reqId, (unsigned)s_chunk);
  snprintf(pl, sizeof(pl), "%u", (unsigned)OTA_CHUNK_SIZE);
  m.publish(topic, pl);
}

static void fail(PubSubClient& m, const char* why) {
  LOGF("[OTA] FAILED: %s\n", why);
  Update.abort();
  s_active = false;
  JsonDocument d; d["fw_state"] = "FAILED"; d["fw_error"] = why;
  publish_json(m, d);
}

void ota_on_boot(PubSubClient& m) {
  JsonDocument d;
  d["current_fw_title"] = FW_TITLE;
  d["current_fw_version"] = FW_VERSION;
  Preferences p;
  p.begin("ota", false);
  if (p.getBool("done", false)) { d["fw_state"] = "UPDATED"; p.putBool("done", false); }
  p.end();
  publish_json(m, d);
}

void ota_on_attributes(PubSubClient& m, JsonObjectConst a) {
  if (s_active) return;
  const char* ver = a["fw_version"].as<const char*>();
  uint32_t size = a["fw_size"].as<uint32_t>();
  if (!ver || size == 0) return;
  if (strcmp(ver, FW_VERSION) == 0) return;       // da la ban moi nhat

  const char* title = a["fw_title"].as<const char*>();
  if (title && strcmp(title, FW_TITLE) != 0)
    LOGF("[OTA] warning: package title '%s' != '%s'\n", title, FW_TITLE);

  LOGF("[OTA] ban moi %s (%u bytes), bat dau tai...\n", ver, (unsigned)size);
  if (!Update.begin(size)) { fail(m, "Update.begin failed (partition?)"); return; }

  const char* alg = a["fw_checksum_algorithm"].as<const char*>();
  const char* sum = a["fw_checksum"].as<const char*>();
  if (alg && sum && !strcasecmp(alg, "MD5")) Update.setMD5(sum);
  else LOGF("[OTA] checksum '%s' not verified by device\n", alg ? alg : "none");
  s_size     = size;
  s_received = 0;
  s_chunk    = 0;
  s_lastMs   = millis();
  s_reqId++;
  s_active   = true;
  s_startMs = millis();
  LOGF("[OTA] start: heap free=%u min=%u\n", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap());
  send_state(m, "DOWNLOADING");
  request_chunk(m);
}

void ota_on_chunk(PubSubClient& m, const char* topic, const uint8_t* data, unsigned len) {
  if (!s_active) return;
  const char* p = strstr(topic, "/chunk/");
  if (!p || (uint32_t)atoi(p + 7) != s_chunk) return;

  if (Update.write((uint8_t*)data, len) != len) { fail(m, "flash write error"); return; }
  s_received += len;
  s_chunk++;
  s_lastMs = millis();
  LOGF("[OTA] %u/%u\n", (unsigned)s_received, (unsigned)s_size);

  if (s_received < s_size) { request_chunk(m); return; }

  LOGF("[OTA] downloaded %u B in %lu ms, heap free=%u min=%u\n", (unsigned)s_received,
       (unsigned long)(millis() - s_startMs), (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap());
  send_state(m, "DOWNLOADED");
  if (!Update.end()) { fail(m, "Update.end failed"); return; }
  send_state(m, "VERIFIED");
  send_state(m, "UPDATING");
  Preferences pf; pf.begin("ota", false); pf.putBool("done", true); pf.end();
  m.loop();
  delay(500);
  ESP.restart();
}

void ota_tick(PubSubClient& m) {
  if (s_active && millis() - s_lastMs > OTA_TIMEOUT_MS) fail(m, "timeout");
}
