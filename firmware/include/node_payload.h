#pragma once
#include <stddef.h>
#include <stdint.h>

// Builds the sensor/relay JSON object of the BLE contract (ble_contract.h) from g_state and the relay state.
// newline = true appends '\n' (BLE line framing). Returns the length written, or 0 if it did not fit.
size_t node_payload_build(char* out, size_t size, uint32_t seq, bool newline,
                          const char* sample_id = nullptr);
