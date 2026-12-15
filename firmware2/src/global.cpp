#include "global.h"

DeskState g_state;
SemaphoreHandle_t g_state_mutex = nullptr;
SemaphoreHandle_t g_i2c_mutex = nullptr;
QueueHandle_t g_sample_queue = nullptr;
QueueHandle_t g_ble_cmd_queue = nullptr;

const char* posture_name(Posture p) {
  switch (p) {
    case POSTURE_GOOD:      return "good";
    case POSTURE_TOO_CLOSE: return "too_close";
    case POSTURE_ABSENT:    return "absent";
    default:                return "unknown";
  }
}

void global_init() {
  g_state_mutex = xSemaphoreCreateMutex();
  g_i2c_mutex = xSemaphoreCreateMutex();
  g_sample_queue = xQueueCreate(32, sizeof(AiSample));
  g_ble_cmd_queue = xQueueCreate(8, sizeof(BleCommand));
  g_state = DeskState();
}

DeskState state_snapshot() {
  STATE_LOCK();
  DeskState copy = g_state;
  STATE_UNLOCK();
  return copy;
}

static float r1(float x) { return roundf(x * 10.0f) / 10.0f; }

void state_to_json(const DeskState& s, JsonDocument& doc) {
  if (!isnan(s.temperature)) doc["temperature"] = r1(s.temperature);
  if (!isnan(s.humidity))    doc["humidity"] = r1(s.humidity);
  if (s.light >= 0)          doc["light"] = s.light;
  if (s.distance >= 0)       doc["distance"] = r1(s.distance);
  doc["motion"] = s.motion;
  doc["presence"] = s.present;
  doc["posture"] = posture_name(s.posture);
  doc["posture_conf"] = r1(s.posture_conf * 100.0f);
  doc["sit_minutes"] = r1(s.sit_seconds / 60.0f);
  doc["pomodoro_min"] = s.pomodoro_min;
  doc["break_alert"] = s.break_alert;
  doc["fan"] = s.fan_on;
  doc["fan_auto"] = s.fan_auto;
  doc["rgb_auto"] = s.rgb_auto;
  doc["rssi"] = s.rssi;
  doc["uptime"] = s.uptime_s;
  doc["ble_link"] = s.ble_ok;
  if (s.remote_relays >= 0) {
    for (int i = 0; i < BLE_REMOTE_RELAYS; i++) {
      char key[8];
      snprintf(key, sizeof(key), "relay%d", i + 1);
      doc[key] = (s.remote_relays & (1 << i)) != 0;
    }
  }
}
