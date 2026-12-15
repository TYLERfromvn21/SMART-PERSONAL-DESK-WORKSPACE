// Local logic for the sitting timer, automatic fan control, and uptime
#include "global.h"
#include "tasks.h"
#include <esp_timer.h>

void logic_task(void* pv) {
  uint32_t absent_s = 0;
  uint64_t alert_id = static_cast<uint64_t>(esp_random()) << 32;
  TickType_t last = xTaskGetTickCount();
  for (;;) {
    int64_t triggered_us = 0;
    STATE_LOCK();
    g_state.uptime_s = millis() / 1000;

    if (g_state.present) {
      absent_s = 0;
      g_state.sit_seconds++;
      const bool alert = g_state.sit_seconds >= (uint32_t)g_state.pomodoro_min * 60UL;
      if (alert && !g_state.break_alert) {
        triggered_us = esp_timer_get_time();
        g_state.break_alert_id = ++alert_id;
      }
      g_state.break_alert = alert;
    } else {
      absent_s++;
      if (absent_s >= BREAK_RESET_SEC) {          // Count a long absence as a break.
        g_state.sit_seconds = 0;
        g_state.break_alert = false;
      }
    }

    if (g_state.fan_auto && !isnan(g_state.temperature)) {
      if (g_state.temperature >= FAN_ON_TEMP) g_state.fan_on = true;
      else if (g_state.temperature <= FAN_OFF_TEMP) g_state.fan_on = false;
    }
    STATE_UNLOCK();
    if (triggered_us) {
      LOGF("[MEASURE] {\"event_type\":\"break_alert_start\",\"alert_id\":\"%016llx\","
           "\"timestamp\":%lld,\"unit\":\"us\"}\n",
           static_cast<unsigned long long>(alert_id), static_cast<long long>(triggered_us));
    }
    vTaskDelayUntil(&last, pdMS_TO_TICKS(1000));
  }
}
