#pragma once
#include "global.h"
// Shared control API for the local web server (T07) and CoreIOT RPC (T11/T12).
void ctrl_set_fan(bool on);                 // Switch to manual mode.
void ctrl_set_fan_auto(bool a);
void ctrl_set_rgb(uint32_t color);          // Manual mode
void ctrl_set_rgb_auto();
void ctrl_reset_pomodoro();
void ctrl_set_pomodoro_min(int m);
void ctrl_show_message(const char* text, int secs);
