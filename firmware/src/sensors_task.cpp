// Read the DHT20 (I2C), analog light sensor, ultrasonic sensor (OhStem HC-SR04 style), and PIR.
#include <Wire.h>
#include "DHT20.h"
#include "global.h"
#include "tasks.h"
#include "ble_sender.h"
#include "node_payload.h"

#define DHT_FAIL_LIMIT 3

static DHT20 dht20;

static float ultra_once() {
  digitalWrite(ULTRA_TRIG_PIN, LOW);  delayMicroseconds(3);
  digitalWrite(ULTRA_TRIG_PIN, HIGH); delayMicroseconds(10);
  digitalWrite(ULTRA_TRIG_PIN, LOW);
  unsigned long d = pulseIn(ULTRA_ECHO_PIN, HIGH, 25000UL);   // timeout 25ms ~ 4m
  if (d == 0) return -1;
  float cm = d * 0.0343f / 2.0f;
  return (cm > MAX_DIST_CM) ? -1 : cm;
}

// Use the median of three readings to reduce noise.
static float ultra_median() {
  float v[3];
  for (int i = 0; i < 3; i++) { v[i] = ultra_once(); vTaskDelay(pdMS_TO_TICKS(8)); }
  if (v[0] > v[1]) { float t = v[0]; v[0] = v[1]; v[1] = t; }
  if (v[1] > v[2]) { float t = v[1]; v[1] = v[2]; v[2] = t; }
  if (v[0] > v[1]) { float t = v[0]; v[0] = v[1]; v[1] = t; }
  return v[1];
}

void sensors_task(void* pv) {
  pinMode(ULTRA_TRIG_PIN, OUTPUT);
  pinMode(ULTRA_ECHO_PIN, INPUT);
  pinMode(PIR_PIN, INPUT);
  analogReadResolution(12);

  I2C_LOCK();
  bool ok = dht20.begin(I2C_SDA, I2C_SCL);
  I2C_UNLOCK();
  LOGF("[SENSOR] DHT20 %s\n", ok ? "OK" : "NOT FOUND (check I2C wiring)");

  uint32_t n = 0;
  uint32_t sequence = 0;
  int dht_fail = 0;
  TickType_t last = xTaskGetTickCount();
  for (;;) {
    // ---- Fast (5 Hz): ultrasonic sensor and PIR ----
    float d = ultra_median();
    uint8_t pir = digitalRead(PIR_PIN) ? 1 : 0;

    AiSample s{ d < 0 ? MAX_DIST_CM : d, pir };
#ifndef BLE_SENSOR_NODE
    xQueueSend(g_sample_queue, &s, 0);
#endif
#if defined(DATA_COLLECT_MODE) || defined(BLE_SENSOR_NODE)
    Serial.printf("[T04],%lu,%.1f,%u\n", millis(), s.dist, static_cast<unsigned>(s.motion));
#endif

    STATE_LOCK();
    g_state.distance = d;
    g_state.motion = pir;
    STATE_UNLOCK();

#ifdef BLE_SENSOR_NODE
    // Send the posture sample before the slower DHT20 read.
    char payload[160];
    if (node_payload_build(payload, sizeof(payload), sequence++, true)) ble_sender_send(payload);
#endif

    // ---- Slow (every 2 s): DHT20 and light sensor ----
    if (n % 10 == 0) {
      I2C_LOCK();
      int rc = dht20.read();            // DHT20_OK = 0
      float t = dht20.getTemperature();
      float h = dht20.getHumidity();
      I2C_UNLOCK();

      int raw = analogRead(LIGHT_PIN);
      int pct = raw * 100 / 4095;
      if (LIGHT_INVERT) pct = 100 - pct;

      STATE_LOCK();
      if (rc == DHT20_OK) {
        g_state.temperature = t;
        g_state.humidity = h;
        dht_fail = 0;
      } else if (++dht_fail >= DHT_FAIL_LIMIT) {
        g_state.temperature = NAN;
        g_state.humidity = NAN;
      }
      g_state.light = pct;
      STATE_UNLOCK();

      LOGF("[SENSOR] T=%.1fC H=%.1f%% Light=%d%% (raw %d) Dist=%.1fcm PIR=%d rc=%d\n",
           t, h, pct, raw, d, pir, rc);
    }

    n++;
    vTaskDelayUntil(&last, pdMS_TO_TICKS(SAMPLE_PERIOD_MS));
  }
}
