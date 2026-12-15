#pragma once
#include <PubSubClient.h>
#include <ArduinoJson.h>
// CoreIOT/ThingsBoard OTA (T14) receives firmware chunks over MQTT.
void ota_on_boot(PubSubClient& m);                                  // Report the current version.
void ota_on_attributes(PubSubClient& m, JsonObjectConst shared);    // Read fw_title, fw_version, fw_size, and related attributes.
void ota_on_chunk(PubSubClient& m, const char* topic, const uint8_t* data, unsigned len);
void ota_tick(PubSubClient& m);                                     // Check for a timeout.
bool ota_active();
void ota_reset();
void ota_measure_restore();
void ota_measure_boot();
