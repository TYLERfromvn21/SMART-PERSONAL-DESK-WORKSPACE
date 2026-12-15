#pragma once
// Optional WiFi + MQTT link from the sensor/actuator node to the local IoT Gateway (built with -D ACTUATOR_WIFI).
//   publishes  NODE_TOPIC_TELEMETRY (JSON, every NODE_MQTT_PUBLISH_MS and on every relay change)
//   publishes  NODE_TOPIC_STATUS    "online" (retained; the broker publishes "offline" as last will)
//   subscribes NODE_TOPIC_CMD       relay commands, same syntax as BLE ("R1=1", "ALL=0")
void gateway_link_task(void* pv);
