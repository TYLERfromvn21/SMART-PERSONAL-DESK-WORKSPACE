#pragma once
#include <Arduino.h>

// =====================  WIFI  =====================
#define WIFI_SSID        "YOUR_WIFI_SSID"
#define WIFI_PASS        "YOUR_WIFI_PASSWORD"

// =====================  COREIOT  =====================
// Access token for the CoreIOT device "smart-desk-node" (Devices -> Copy access token).
#define COREIOT_HOST     "app.coreiot.io"
#define COREIOT_PORT     1883
#define COREIOT_TOKEN    "wknowgz48ncxxnbmzcbaN"
#define TELEMETRY_MS     5000

// =====================  FIRMWARE / OTA  =====================
#define FW_TITLE         "smart-desk-fw"
#define FW_VERSION       "1.0.0"      // Increase the version for a new OTA build.
#define OTA_CHUNK_SIZE   4096
#define OTA_TIMEOUT_MS   20000
#define MDNS_NAME        "smartdesk"  // http://smartdesk.local

// =====================  PIN MAP (YoloUNO)  =====================
// Verify the GPIO mapping against your shield labels (see the root README).
#define I2C_SDA          11           // From the sample: Wire.begin(11, 12)
#define I2C_SCL          12
#define LCD_ADDR         0x21         // Sample LCD address: 33 = 0x21
#define NEO_PIN          45           // Onboard RGB LED. Use the Grove pin for the external 4-LED module.
#define NEO_COUNT        1
#define STATUS_LED_PIN   48           // Onboard LED

// =====================  BLE SENSOR (firmware/)  =====================
#define BLE_SENSOR_NAME          "YOLO-UNO-SENSOR-1"
#define BLE_SENSOR_SERVICE_UUID  "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define BLE_SENSOR_NOTIFY_UUID  "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"
#define BLE_SENSOR_COMMAND_UUID "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"   // Write relay commands such as "R1=1" or "ALL=0".
#define BLE_REMOTE_RELAYS       4                                          // Number of virtual relays on the Sensor Node

#define ULTRA_TRIG_PIN   6            // D3
#define ULTRA_ECHO_PIN   7            // D4
#define PIR_PIN          8            // D5
#define FAN_PIN          10           // D7 (Mini fan module)
#define LIGHT_PIN        1            // A0 (Analog light sensor)
#define LIGHT_INVERT     false        // Set to true if brighter light gives a lower reading.

// =====================  THRESHOLDS & LOGIC  =====================
#define MAX_DIST_CM          400.0f
#define TOO_CLOSE_CM         35.0f    // < 35 cm: too close to the screen
#define ABSENT_CM            120.0f   // >= 120 cm or no echo: nobody at the desk
#define FAN_ON_TEMP          30.0f
#define FAN_OFF_TEMP         28.5f
#define LOCAL_AUTO_DEFAULT   false    // false: cloud rule chain controls the fan. true: local automatic control.
#define POMODORO_MIN_DEFAULT 25       // Use 1 minute for a short demo.
#define BREAK_RESET_SEC      60       // Reset the sitting timer after at least 60 s away.

// =====================  AI WINDOW  =====================
#define SAMPLE_PERIOD_MS     200      // 5 Hz
#define AI_WINDOW            20       // 20 samples span a 4-second window.
#define AI_STRIDE            5        // Run inference every 5 samples (about 1 second).

// =====================  EDGE IMPULSE (T04/T05)  =====================
// Install the exported Arduino library in firmware2/lib/ and set its header below.
#define EI_HEADER <desk_posture_inferencing.h>

// =====================  LOG  =====================
#ifdef DATA_COLLECT_MODE
  #define LOGF(...)
#else
  #define LOGF(...) Serial.printf(__VA_ARGS__)
#endif
