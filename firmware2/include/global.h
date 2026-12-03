#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/queue.h"
#include "config.h"

enum Posture : uint8_t { POSTURE_UNKNOWN = 0, POSTURE_GOOD, POSTURE_TOO_CLOSE, POSTURE_ABSENT };
const char* posture_name(Posture p);

// Trang thai dung chung cua ca he thong (thay cho glob_temperature / glob_humidity cua code mau)
struct DeskState {
  float    temperature = NAN;
  float    humidity    = NAN;
  int      light       = -1;       // 0..100 %, -1 = chua nhan du lieu
  float    distance    = -1;       // cm, -1 = khong do duoc
  bool     motion      = false;    // PIR
  bool     present     = false;    // co nguoi ngoi
  Posture  posture     = POSTURE_UNKNOWN;
  float    posture_conf = 0;
  uint32_t sit_seconds = 0;
  bool     break_alert = false;
  uint16_t pomodoro_min = POMODORO_MIN_DEFAULT;
  bool     fan_on      = false;
  bool     fan_auto    = LOCAL_AUTO_DEFAULT;
  bool     rgb_auto    = true;
  uint32_t rgb_color   = 0x00FF00;
  char     lcd_msg[33] = {0};
  uint32_t lcd_msg_until_ms = 0;
  bool     wifi_ok     = false;
  bool     cloud_ok    = false;
  int      rssi        = 0;
  uint32_t uptime_s    = 0;
  bool     ble_ok      = false;    // dang ket noi BLE toi YoloUNO 2
  int16_t  remote_relays = -1;     // bitmask relay ao cua YoloUNO 2 (bit0 = relay 1), -1 = chua biet
};

struct AiSample { float dist; uint8_t motion; };
struct BleCommand { char text[16]; };   // lenh gui xuong YoloUNO 2 qua BLE, vd "R1=1"

extern DeskState g_state;
extern SemaphoreHandle_t g_state_mutex;   // bao ve g_state
extern SemaphoreHandle_t g_i2c_mutex;     // bao ve bus I2C (DHT20 + LCD)
extern QueueHandle_t     g_sample_queue;  // sensors_task / BLE -> ai_task
extern QueueHandle_t     g_ble_cmd_queue; // control (RPC, web) -> ble_task

#define STATE_LOCK()   xSemaphoreTake(g_state_mutex, portMAX_DELAY)
#define STATE_UNLOCK() xSemaphoreGive(g_state_mutex)
#define I2C_LOCK()     xSemaphoreTake(g_i2c_mutex, portMAX_DELAY)
#define I2C_UNLOCK()   xSemaphoreGive(g_i2c_mutex)

void       global_init();
DeskState  state_snapshot();
void       state_to_json(const DeskState& s, JsonDocument& doc);   // dung chung cho telemetry + web API
