// Logic cuc bo: dong ho ngoi (Pomodoro), quat tu dong (neu bat), uptime
#include "global.h"
#include "tasks.h"

void logic_task(void* pv) {
  uint32_t absent_s = 0;
  TickType_t last = xTaskGetTickCount();
  for (;;) {
    STATE_LOCK();
    g_state.uptime_s = millis() / 1000;

    if (g_state.present) {
      absent_s = 0;
      g_state.sit_seconds++;
      if (g_state.sit_seconds >= (uint32_t)g_state.pomodoro_min * 60UL) g_state.break_alert = true;
    } else {
      absent_s++;
      if (absent_s >= BREAK_RESET_SEC) {          // da roi ghe du lau -> coi nhu da nghi
        g_state.sit_seconds = 0;
        g_state.break_alert = false;
      }
    }

    if (g_state.fan_auto && !isnan(g_state.temperature)) {
      if (g_state.temperature >= FAN_ON_TEMP) g_state.fan_on = true;
      else if (g_state.temperature <= FAN_OFF_TEMP) g_state.fan_on = false;
    }
    STATE_UNLOCK();
    vTaskDelayUntil(&last, pdMS_TO_TICKS(1000));
  }
}
