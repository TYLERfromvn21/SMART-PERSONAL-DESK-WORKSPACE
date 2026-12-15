#pragma once
#include <stdint.h>

void ble_sender_begin();
void ble_sender_send(const char* line, const char* sample_id, uint32_t seq);
