#pragma once
#include "global.h"
// API dieu khien dung chung: web server (T07), RPC tu CoreIOT (T11/T12), app mobile deu goi vao day
void ctrl_set_fan(bool on);                 // chuyen sang che do thu cong
void ctrl_set_fan_auto(bool a);
void ctrl_set_rgb(uint32_t color);          // che do thu cong
void ctrl_set_rgb_auto();
void ctrl_reset_pomodoro();
void ctrl_set_pomodoro_min(int m);
void ctrl_show_message(const char* text, int secs);
// Relay ao tren YoloUNO 2 (gui qua BLE). Tra ve false neu sai kenh, chua ket noi BLE hoac hang doi day.
bool ctrl_set_remote_relay(int channel, bool on);
bool ctrl_set_all_remote_relays(bool on);
