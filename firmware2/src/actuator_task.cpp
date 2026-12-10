// Mini fan, RGB LED (NeoPixel from the sample), and status LED
#include <Adafruit_NeoPixel.h>
#include "global.h"
#include "tasks.h"

void actuator_task(void* pv) {
  pinMode(FAN_PIN, OUTPUT);
  digitalWrite(FAN_PIN, LOW);
  pinMode(STATUS_LED_PIN, OUTPUT);
  Adafruit_NeoPixel strip(NEO_COUNT, NEO_PIN, NEO_GRB + NEO_KHZ800);
  strip.begin();
  strip.setBrightness(60);
  strip.clear();
  strip.show();

  uint32_t lastColor = 0xFFFFFFFF;

  for (;;) {
    DeskState s = state_snapshot();
    bool blink = (millis() / 500) % 2;

    digitalWrite(FAN_PIN, s.fan_on ? HIGH : LOW);
    digitalWrite(STATUS_LED_PIN, (millis() / 1000) % 2);      // Blink while the firmware is running.

    uint32_t color;
    if (!s.rgb_auto) color = s.rgb_color;
    else if (s.break_alert)                    color = blink ? 0xFF6600 : 0x000000;   // Blinking orange: take a break
    else if (s.posture == POSTURE_TOO_CLOSE)   color = 0xFF0000;                      // Red: too close
    else if (s.posture == POSTURE_ABSENT)      color = 0x000010;                      // Dim blue: absent
    else if (s.light >= 0 && s.light < 25)     color = 0xFFB060;                      // Warm light in a dark room
    else                                       color = 0x00FF40;                      // Green: good posture
    
    if (color != lastColor) {
      lastColor = color;
      for (int i = 0; i < NEO_COUNT; i++) strip.setPixelColor(i, color);
      strip.show();
    }
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}
