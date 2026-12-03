#include "control.h"

void ctrl_set_fan(bool on) { STATE_LOCK(); g_state.fan_auto = false; g_state.fan_on = on; STATE_UNLOCK(); }
void ctrl_set_fan_auto(bool a) { STATE_LOCK(); g_state.fan_auto = a; STATE_UNLOCK(); }
void ctrl_set_rgb(uint32_t c) { STATE_LOCK(); g_state.rgb_auto = false; g_state.rgb_color = c; STATE_UNLOCK(); }
void ctrl_set_rgb_auto() { STATE_LOCK(); g_state.rgb_auto = true; STATE_UNLOCK(); }
void ctrl_reset_pomodoro() { STATE_LOCK(); g_state.sit_seconds = 0; g_state.break_alert = false; STATE_UNLOCK(); }
void ctrl_set_pomodoro_min(int m) {
  m = constrain(m, 1, 240);
  STATE_LOCK(); g_state.pomodoro_min = (uint16_t)m; STATE_UNLOCK();
}
void ctrl_show_message(const char* text, int secs) {
  secs = constrain(secs, 1, 3600);
  STATE_LOCK();
  strncpy(g_state.lcd_msg, text ? text : "", sizeof(g_state.lcd_msg) - 1);
  g_state.lcd_msg[sizeof(g_state.lcd_msg) - 1] = 0;
  g_state.lcd_msg_until_ms = millis() + (uint32_t)secs * 1000UL;
  STATE_UNLOCK();
}

static bool queue_ble_command(const char* text) {
  STATE_LOCK();
  const bool linked = g_state.ble_ok;
  STATE_UNLOCK();
  if (!linked || !g_ble_cmd_queue) return false;
  BleCommand cmd{};
  strncpy(cmd.text, text, sizeof(cmd.text) - 1);
  return xQueueSend(g_ble_cmd_queue, &cmd, 0) == pdTRUE;
}

bool ctrl_set_remote_relay(int channel, bool on) {
  if (channel < 1 || channel > BLE_REMOTE_RELAYS) return false;
  char text[8];
  snprintf(text, sizeof(text), "R%d=%d", channel, on ? 1 : 0);
  return queue_ble_command(text);
}

bool ctrl_set_all_remote_relays(bool on) { return queue_ble_command(on ? "ALL=1" : "ALL=0"); }
