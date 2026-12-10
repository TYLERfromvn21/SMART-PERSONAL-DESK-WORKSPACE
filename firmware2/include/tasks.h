#pragma once
// FreeRTOS task declarations
void sensors_task(void* pv);    // DHT20, light sensor, ultrasonic sensor, PIR
void ble_task(void* pv);        // BLE central reads data from the Sensor Node
void ai_task(void* pv);         // Posture classification (TinyML or rule-based)
void logic_task(void* pv);      // Sitting timer, automatic fan control, uptime
void display_task(void* pv);    // LCD 1602
void actuator_task(void* pv);   // Fan, RGB LED, and status LED
void net_task(void* pv);        // WiFi + MQTT CoreIOT + RPC
void webserver_task(void* pv);  // Local web server (T07)
