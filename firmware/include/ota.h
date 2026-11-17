#pragma once
#include <PubSubClient.h>
#include <ArduinoJson.h>
// OTA qua CoreIOT/ThingsBoard (T14): firmware duoc tai theo tung chunk qua MQTT
void ota_on_boot(PubSubClient& m);                                  // bao cao phien ban hien tai
void ota_on_attributes(PubSubClient& m, JsonObjectConst shared);    // nhan fw_title/fw_version/fw_size...
void ota_on_chunk(PubSubClient& m, const char* topic, const uint8_t* data, unsigned len);
void ota_tick(PubSubClient& m);                                     // kiem tra timeout
bool ota_active();
void ota_reset();
