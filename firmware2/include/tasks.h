#pragma once
// Khai bao tat ca FreeRTOS task cua firmware
void sensors_task(void* pv);    // DHT20, anh sang, sieu am, PIR
void ble_task(void* pv);        // BLE Central nhan du lieu tu firmware 1
void ai_task(void* pv);         // TinyML / rule-based phan loai tu the ngoi
void logic_task(void* pv);      // pomodoro, quat tu dong, uptime
void display_task(void* pv);    // LCD 1602
void actuator_task(void* pv);   // quat, LED RGB, LED trang thai
void net_task(void* pv);        // WiFi + MQTT CoreIOT + RPC
void webserver_task(void* pv);  // web server cuc bo (T07)
