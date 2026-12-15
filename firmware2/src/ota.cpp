#include <Update.h>
#include <Preferences.h>
#include <esp_timer.h>
#include "global.h"
#include "ota.h"

static bool     s_active = false;
static uint32_t s_size = 0, s_received = 0, s_chunk = 0, s_lastMs = 0;
static uint32_t s_startMs = 0;
static int      s_reqId = 0;
static char     s_attempt_id[17] = {};
static String   s_target_version;
static String   s_boot_record;

static void measure(const char* event, const char* attempt, const char* target,
                    const char* status, const char* detail = nullptr, uint32_t download_ms = 0) {
  JsonDocument doc;
  doc["event_type"] = event;
  doc["attempt_id"] = attempt;
  doc["target_version"] = target;
  doc["version"] = FW_VERSION;
  doc["status"] = status;
  doc["timestamp"] = esp_timer_get_time();
  doc["unit"] = "us";
  if (detail) doc["detail"] = detail;
  if (strcmp(event, "ota_download") == 0) doc["download_ms"] = download_ms;
  String line;
  serializeJson(doc, line);
  LOGF("[MEASURE] %s\n", line.c_str());
}

void ota_measure_restore() {
  Preferences prefs;
  if (!prefs.begin("ota", false)) return;
  s_boot_record = prefs.getString("measure");
  if (!s_boot_record.isEmpty()) prefs.remove("measure");
  prefs.end();
}

void ota_measure_boot() {
  // USB CDC may re-enumerate after reboot. Replay the same confirmation for 30 seconds.
  const int separator = s_boot_record.indexOf(':');
  if (separator != 16 || millis() >= 30000) return;
  const String attempt = s_boot_record.substring(0, separator);
  const String target = s_boot_record.substring(separator + 1);
  measure("ota_boot", attempt.c_str(), target.c_str(), target == FW_VERSION ? "success" : "version_mismatch");
}

bool ota_active() { return s_active; }

void ota_reset() {
  if (!s_active) return;
  measure("ota_failure", s_attempt_id, s_target_version.c_str(), "failed", "MQTT disconnected");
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

static void fail(PubSubClient& m, const char* why);

static void request_chunk(PubSubClient& m) {
  char topic[64], pl[12];
  snprintf(topic, sizeof(topic), "v2/fw/request/%d/chunk/%u", s_reqId, (unsigned)s_chunk);
  snprintf(pl, sizeof(pl), "%u", (unsigned)OTA_CHUNK_SIZE);
  if (!m.publish(topic, pl)) fail(m, "chunk request could not be published");
}

static void fail(PubSubClient& m, const char* why) {
  LOGF("[OTA] FAILED: %s\n", why);
  measure("ota_failure", s_attempt_id, s_target_version.c_str(),
          strcmp(why, "timeout") == 0 ? "timeout" : "failed", why);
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
  if (strcmp(ver, FW_VERSION) == 0) return;       // Already running this version.
  const uint32_t random_high = esp_random();
  const uint32_t random_low = esp_random();
  snprintf(s_attempt_id, sizeof(s_attempt_id), "%08lx%08lx",
           static_cast<unsigned long>(random_high), static_cast<unsigned long>(random_low));
  s_target_version = ver;
  measure("ota_start", s_attempt_id, s_target_version.c_str(), "started");

  const char* title = a["fw_title"].as<const char*>();
  if (!title || strcmp(title, FW_TITLE) != 0) {
    fail(m, "package title does not match this board");
    return;
  }

  const char* alg = a["fw_checksum_algorithm"].as<const char*>();
  const char* sum = a["fw_checksum"].as<const char*>();
  if (!alg || strcasecmp(alg, "MD5") || !sum ||
      strlen(sum) != 32 || strspn(sum, "0123456789abcdefABCDEF") != 32) {
    fail(m, "package requires a valid MD5 checksum");
    return;
  }

  LOGF("[OTA] New version %s (%u bytes), preparing the update...\n", ver, (unsigned)size);
  if (!Update.begin(size)) { fail(m, "Update.begin failed (partition?)"); return; }
  if (!Update.setMD5(sum)) { fail(m, "could not set MD5 checksum"); return; }
  s_size     = size;
  s_received = 0;
  s_chunk    = 0;
  s_lastMs   = millis();
  s_reqId++;
  s_active   = true;
  LOGF("[OTA] start: heap free=%u min=%u\n", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap());
  send_state(m, "DOWNLOADING");
  s_startMs = millis();
  request_chunk(m);
}

void ota_on_chunk(PubSubClient& m, const char* topic, const uint8_t* data, unsigned len) {
  if (!s_active) return;
  char expected_topic[64];
  snprintf(expected_topic, sizeof(expected_topic), "v2/fw/response/%d/chunk/%u",
           s_reqId, static_cast<unsigned>(s_chunk));
  if (strcmp(topic, expected_topic) != 0) return;
  const uint32_t remaining = s_size - s_received;
  const uint32_t expected_size = remaining < OTA_CHUNK_SIZE ? remaining : OTA_CHUNK_SIZE;
  if (len != expected_size) { fail(m, "unexpected chunk size"); return; }

  if (Update.write((uint8_t*)data, len) != len) { fail(m, "flash write error"); return; }
  s_received += len;
  s_chunk++;
  s_lastMs = millis();
  LOGF("[OTA] %u/%u\n", (unsigned)s_received, (unsigned)s_size);

  if (s_received < s_size) { request_chunk(m); return; }

  const uint32_t download_ms = millis() - s_startMs;
  measure("ota_download", s_attempt_id, s_target_version.c_str(), "downloaded", nullptr, download_ms);
  LOGF("[OTA] downloaded %u B in %lu ms, heap free=%u min=%u\n", (unsigned)s_received,
       (unsigned long)download_ms, (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap());
  send_state(m, "DOWNLOADED");
  if (!Update.end()) { fail(m, "Update.end failed"); return; }
  send_state(m, "VERIFIED");
  send_state(m, "UPDATING");
  Preferences pf;
  const String record = String(s_attempt_id) + ":" + s_target_version;
  if (pf.begin("ota", false)) {
    pf.putBool("done", true);
    if (!pf.putString("measure", record))
      measure("ota_failure", s_attempt_id, s_target_version.c_str(), "confirmation_unavailable", "Could not store attempt ID");
    pf.end();
  } else {
    measure("ota_failure", s_attempt_id, s_target_version.c_str(), "confirmation_unavailable", "Could not open OTA preferences");
  }
  delay(500);
  ESP.restart();
}

void ota_tick(PubSubClient& m) {
  if (s_active && millis() - s_lastMs > OTA_TIMEOUT_MS) fail(m, "timeout");
}
