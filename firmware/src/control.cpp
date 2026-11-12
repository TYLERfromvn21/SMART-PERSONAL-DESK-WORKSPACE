#include "control.h"

void ctrl_set_fan(bool on) { STATE_LOCK(); g_state.fan_auto = false; g_state.fan_on = on; STATE_UNLOCK(); }
void ctrl_set_fan_auto(bool a) { STATE_LOCK(); g_state.fan_auto = a; STATE_UNLOCK(); }
void ctrl_set_rgb(uint32_t c) { STATE_LOCK(); g_state.rgb_auto = false; g_state.rgb_color = c; STATE_UNLOCK(); }
void ctrl_set_rgb_auto() { STATE_LOCK(); g_state.rgb_auto = true; STATE_UNLOCK(); }
void ctrl_reset_pomodoro() { STATE_LOCK(); g_state.sit_seconds = 0; g_state.break_alert = false; STATE_UNLOCK(); }
void ctrl_set_pomodoro_min(uint16_t m) { if (m < 1) m = 1; STATE_LOCK(); g_state.pomodoro_min = m; STATE_UNLOCK(); }
void ctrl_show_message(const char* text, uint16_t secs) {
  STATE_LOCK();
  strncpy(g_state.lcd_msg, text ? text : "", sizeof(g_state.lcd_msg) - 1);
  g_state.lcd_msg[sizeof(g_state.lcd_msg) - 1] = 0;
  g_state.lcd_msg_until_ms = millis() + (uint32_t)secs * 1000UL;
  STATE_UNLOCK();
}
