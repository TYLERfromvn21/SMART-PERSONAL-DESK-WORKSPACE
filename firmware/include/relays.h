#pragma once
#include <stddef.h>
#include <stdint.h>

// Virtual relays of the sensor/actuator node. Thread-safe: callable from the BLE stack, MQTT and FreeRTOS tasks.
uint8_t  relays_get();                    // bitmask, bit0 = relay 1
uint32_t relays_version();                // increments on every change (lets publishers react immediately)
void     relays_set(int channel, bool on);
void     relays_set_all(bool on);
// Parses one command ("R1=1", "ALL=0", see ble_contract.h). source is only used for the log line.
bool     relays_apply_command(const char* data, size_t length, const char* source);
void     relays_task(void* pv);           // drives the LED / fan pin / NeoPixel from the relay state
