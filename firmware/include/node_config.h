#pragma once
// Settings of the BLE sensor/actuator node (YoloUNO 2, env yolo1_sensor / yolo1_sensor_wifi).
// Committed defaults: override any of them in your own firmware/include/config.h (which is included first).
#include "config.h"

// ---------------- Virtual relays ----------------
// There is no relay board, so each "relay" drives something visible on the YoloUNO, or nothing at all.
// Set a pin to -1 for a state-only relay.
#define RELAY_COUNT 4
#ifndef RELAY1_PIN
#define RELAY1_PIN  STATUS_LED_PIN   // relay 1 "desk lamp": onboard LED (GPIO 48)
#endif
#ifndef RELAY2_PIN
#define RELAY2_PIN  FAN_PIN          // relay 2 "fan": mini fan module on D7, if plugged in
#endif
#ifndef RELAY3_PIN
#define RELAY3_PIN  -1               // relay 3: shown on the onboard RGB LED instead (see RELAY_NEOPIXEL_CH)
#endif
#ifndef RELAY4_PIN
#define RELAY4_PIN  -1               // relay 4: state only
#endif
#ifndef RELAY_ACTIVE_HIGH
#define RELAY_ACTIVE_HIGH true
#endif
#ifndef RELAY_NEOPIXEL_CH
#define RELAY_NEOPIXEL_CH 3          // relay shown on the onboard NeoPixel (NEO_PIN); 0 = none
#endif
#ifndef RELAY_NEOPIXEL_COLOR
#define RELAY_NEOPIXEL_COLOR 0xFFFFFF
#endif

// ---------------- Optional WiFi link to the local IoT Gateway (env yolo1_sensor_wifi) ----------------
// IP of the PC running Mosquitto + gateway.py. Uses WIFI_SSID / WIFI_PASS from config.h.
#ifndef LOCAL_MQTT_HOST
#define LOCAL_MQTT_HOST "192.168.1.10"
#endif
#ifndef LOCAL_MQTT_PORT
#define LOCAL_MQTT_PORT 1883
#endif
#ifndef NODE_MQTT_PUBLISH_MS
#define NODE_MQTT_PUBLISH_MS 2000
#endif
// Topics must match gateway/config.py (NODE_TOPIC_PREFIX).
#define NODE_TOPIC_TELEMETRY "smartdesk/actuator/telemetry"   // node -> gateway, JSON (same fields as the BLE line)
#define NODE_TOPIC_STATUS    "smartdesk/actuator/status"      // node -> gateway, "online" / "offline" (LWT, retained)
#define NODE_TOPIC_CMD       "smartdesk/actuator/cmd"         // gateway -> node, same commands as BLE ("R1=1")
