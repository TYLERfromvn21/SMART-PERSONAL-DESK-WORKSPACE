#include <Arduino.h>
#include <Wire.h>
#include "global.h"
#include "tasks.h"
#include "ble_sender.h"

#ifdef BLE_SENSOR_NODE
  #define SENSORS_STACK 6144
#else
  #define SENSORS_STACK 4096
#endif

void setup() {
  Serial.begin(115200);
  delay(300);
  LOGF("\n=== Smart Desk %s (%s) ===\n", FW_TITLE, FW_VERSION);

  global_init();
  Wire.begin(I2C_SDA, I2C_SCL);
  
#ifdef BLE_SENSOR_NODE
  ble_sender_begin();
  LOGF("[BLE] advertising as %s\n", BLE_SENSOR_DEVICE_NAME);
#endif

  xTaskCreate(sensors_task,   "sensors",   4096,  NULL, 3, NULL);
#ifndef BLE_SENSOR_NODE
  xTaskCreate(ai_task,        "ai",        12288, NULL, 2, NULL);
  xTaskCreate(logic_task,     "logic",     3072,  NULL, 2, NULL);
  xTaskCreate(display_task,   "display",   4096,  NULL, 2, NULL);
  xTaskCreate(actuator_task,  "actuator",  3072,  NULL, 2, NULL);
#endif
#if !defined(DATA_COLLECT_MODE) && !defined(BLE_SENSOR_NODE)
  xTaskCreate(net_task,       "net",       10240, NULL, 2, NULL);
  xTaskCreate(webserver_task, "web",       8192,  NULL, 1, NULL);
#endif
}

void loop() {
  vTaskDelay(pdMS_TO_TICKS(1000));
}
