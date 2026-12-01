#pragma once
// BLE contract between firmware/ (peripheral = sensor node) and firmware2/ (central).
//
// The first three values MUST stay identical to firmware2/include/config.h (same identifiers on purpose, so a
// `git grep BLE_SENSOR_` finds both sides). Change them only after agreeing with the firmware2 owner.
//
// This header is committed on purpose: firmware/include/config.h is git-ignored and never reaches teammates.
#define BLE_SENSOR_NAME         "YOLO-UNO-SENSOR-1"
#define BLE_SENSOR_SERVICE_UUID "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define BLE_SENSOR_NOTIFY_UUID  "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"   // peripheral -> central, NOTIFY only

// Peripheral-side setting, NOT part of the contract (the central reassembles lines by '\n').
// 20 bytes is the safe size for the default ATT MTU; raise it only after an MTU exchange is confirmed.
#ifndef BLE_NOTIFY_CHUNK_BYTES
#define BLE_NOTIFY_CHUNK_BYTES 20
#endif

// Payload sent on the notify characteristic: one JSON object per line, '\n' terminated, possibly split across notifies.
//   {"seq":N,"distance_cm":X|null,"motion":0|1,"temperature_c":X|null,"humidity_pct":X|null,"light_pct":N}
// null = sensor value unavailable. Field names are part of the contract, see sensors_task.cpp.