#pragma once
#include <Arduino.h>

// =====================  WIFI  =====================
#define WIFI_SSID        "YOUR_WIFI_SSID"
#define WIFI_PASS        "YOUR_WIFI_PASSWORD"

// =====================  COREIOT  =====================
// Token cua thiet bi "smart-desk-node" tao tren CoreIOT (Devices -> Copy access token)
#define COREIOT_HOST     "app.coreiot.io"
#define COREIOT_PORT     1883
#define COREIOT_TOKEN    "PASTE_DESK_DEVICE_ACCESS_TOKEN"
#define TELEMETRY_MS     5000

// =====================  FIRMWARE / OTA  =====================
#define FW_TITLE         "smart-desk-fw"
#define FW_VERSION       "1.0.0"      // tang so nay khi build ban OTA moi
#define OTA_CHUNK_SIZE   4096
#define OTA_TIMEOUT_MS   20000
#define MDNS_NAME        "smartdesk"  // http://smartdesk.local

// =====================  PIN MAP (YoloUNO)  =====================
// KIEM TRA LAI theo mat shield cua ban (xem README muc "Kiem tra chan").
#define I2C_SDA          11           // giong code mau: Wire.begin(11, 12)
#define I2C_SCL          12
#define LCD_ADDR         0x21         // code mau: LiquidCrystal_I2C lcd(33,16,2) -> 33 = 0x21
#define NEO_PIN          45           // LED RGB onboard (code mau). Doi sang chan Grove neu dung module 4 LED
#define NEO_COUNT        1
#define STATUS_LED_PIN   48           // LED onboard (code mau)

// =====================  BLE SENSOR (FIRMWARE 1)  =====================
#define BLE_SENSOR_NAME          "YOLO-UNO-SENSOR-1"
#define BLE_SENSOR_SERVICE_UUID  "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define BLE_SENSOR_NOTIFY_UUID  "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"
#define BLE_SENSOR_COMMAND_UUID "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"   // ghi lenh relay: "R1=1", "ALL=0"
#define BLE_REMOTE_RELAYS       4                                          // so relay ao tren YoloUNO 2

#define ULTRA_TRIG_PIN   6            // D3
#define ULTRA_ECHO_PIN   7            // D4
#define PIR_PIN          8            // D5
#define FAN_PIN          10           // D7 (module quat mini)
#define LIGHT_PIN        1            // A0 (cam bien anh sang, analog)
#define LIGHT_INVERT     false        // true neu module cang sang cang ra gia tri thap

// =====================  NGUONG & LOGIC  =====================
#define MAX_DIST_CM          400.0f
#define TOO_CLOSE_CM         35.0f    // < 35cm: ngoi qua gan man hinh
#define ABSENT_CM            120.0f   // > 120cm hoac khong co echo: vang mat
#define FAN_ON_TEMP          30.0f
#define FAN_OFF_TEMP         28.5f
#define LOCAL_AUTO_DEFAULT   false    // false: quat do RuleChain (cloud) dieu khien; true: tu dong tai cho
#define POMODORO_MIN_DEFAULT 25       // khi demo co the dat 1 phut
#define BREAK_RESET_SEC      60       // vang mat >= 60s thi tinh la da nghi, reset dong ho ngoi

// =====================  AI WINDOW  =====================
#define SAMPLE_PERIOD_MS     200      // 5 Hz
#define AI_WINDOW            20       // 20 mau = 4 giay (ban rule-based)
#define AI_STRIDE            5        // suy luan moi 1 giay

// =====================  EDGE IMPULSE (T04/T05)  =====================
// Sau khi export "Arduino library" tu Edge Impulse, chep vao firmware/lib/ roi doi ten header ben duoi.
#define EI_HEADER <desk_posture_inferencing.h>

// =====================  LOG  =====================
#ifdef DATA_COLLECT_MODE
  #define LOGF(...)
#else
  #define LOGF(...) Serial.printf(__VA_ARGS__)
#endif
