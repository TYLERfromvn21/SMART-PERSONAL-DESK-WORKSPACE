// LCD 1602 I2C (dung thu vien LiquidCrystal_I2C trong code mau)
#include <Wire.h>
#include "LiquidCrystal_I2C.h"
#include "global.h"
#include "tasks.h"

static LiquidCrystal_I2C lcd(LCD_ADDR, 16, 2);

// Ghi 1 dong, tu dong chen khoang trang -> khong can lcd.clear() (tranh nhap nhay)
static void put(int row, const char* txt) {
  char b[17];
  snprintf(b, sizeof(b), "%-16.16s", txt);
  lcd.setCursor(0, row);
  lcd.print(b);
}

void display_task(void* pv) {
  I2C_LOCK();
  lcd.begin();
  lcd.backlight();
  I2C_UNLOCK();

  for (;;) {
    DeskState s = state_snapshot();
    char l0[40], l1[40];
    l0[0] = l1[0] = 0;

    if (s.lcd_msg[0] && millis() < s.lcd_msg_until_ms) {            // thong diep tu cloud/web
      snprintf(l0, sizeof(l0), "%.16s", s.lcd_msg);
      if (strlen(s.lcd_msg) > 16) snprintf(l1, sizeof(l1), "%.16s", s.lcd_msg + 16);
    } else if (s.break_alert) {
      snprintf(l0, sizeof(l0), "NGHI GIAI LAO!");
      snprintf(l1, sizeof(l1), "Di bo 5 phut");
    } else if (s.posture == POSTURE_TOO_CLOSE) {
      snprintf(l0, sizeof(l0), "NGOI QUA GAN!");
      snprintf(l1, sizeof(l1), "Lui ra %d cm", (int)TOO_CLOSE_CM);
    } else {
      switch ((millis() / 3000) % 3) {
        case 0:
          if (isnan(s.temperature)) snprintf(l0, sizeof(l0), "T:-- H:--");
          else snprintf(l0, sizeof(l0), "T:%.1fC H:%.0f%%", s.temperature, s.humidity);
          if (s.light < 0) snprintf(l1, sizeof(l1), "Sang:-- D:%dcm", (int)s.distance);
          else snprintf(l1, sizeof(l1), "Sang:%d%% D:%dcm", s.light, (int)s.distance);
          break;
        case 1:
          snprintf(l0, sizeof(l0), "Ngoi %02lu:%02lu/%02u:00",
                   (unsigned long)(s.sit_seconds / 60), (unsigned long)(s.sit_seconds % 60), s.pomodoro_min);
          snprintf(l1, sizeof(l1), "Tu the: %s", posture_name(s.posture));
          break;
        default:
          snprintf(l0, sizeof(l0), "WiFi:%s Cloud:%s", s.wifi_ok ? "OK" : "--", s.cloud_ok ? "OK" : "--");
          snprintf(l1, sizeof(l1), "FW %s", FW_VERSION);
          break;
      }
    }

    I2C_LOCK();
    put(0, l0);
    put(1, l1);
    I2C_UNLOCK();
    vTaskDelay(pdMS_TO_TICKS(500));
  }
}
