#include <Arduino.h>
#include <Wire.h>
#include "global.h"
#include "tasks.h"
#include "ota.h"

void setup() {
  Serial.begin(115200);
  delay(300);
  LOGF("\n=== Smart Desk %s (%s) ===\n", FW_TITLE, FW_VERSION);

  LOGF("[BOOT] flash=%u MB, sketch=%u B, next OTA slot=%u B, free heap=%u B\n",
       static_cast<unsigned>(ESP.getFlashChipSize() / (1024 * 1024)),
       static_cast<unsigned>(ESP.getSketchSize()), static_cast<unsigned>(ESP.getFreeSketchSpace()),
       static_cast<unsigned>(ESP.getFreeHeap()));

  global_init();
#ifndef DATA_COLLECT_MODE
  ota_measure_restore();
#endif
  Wire.begin(I2C_SDA, I2C_SCL);   // Same I2C pins as the sample

  //                  function      name        stack  arg   prio handle
#ifdef DATA_COLLECT_MODE
  xTaskCreate(sensors_task,   "sensors",   4096,  NULL, 3, NULL);
#else
  xTaskCreate(ble_task,       "ble",       6144,  NULL, 3, NULL);
#endif
  xTaskCreate(ai_task,        "ai",        12288, NULL, 2, NULL);
  xTaskCreate(logic_task,     "logic",     3072,  NULL, 2, NULL);
  xTaskCreate(display_task,   "display",   4096,  NULL, 2, NULL);
  xTaskCreate(actuator_task,  "actuator",  3072,  NULL, 2, NULL);
#ifndef DATA_COLLECT_MODE
  xTaskCreate(net_task,       "net",       10240, NULL, 2, NULL);
  xTaskCreate(webserver_task, "web",       8192,  NULL, 1, NULL);
#endif
}

void loop() {
#ifndef DATA_COLLECT_MODE
  ota_measure_boot();
#endif
  vTaskDelay(pdMS_TO_TICKS(1000));
}
