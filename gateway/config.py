"""Gateway settings. Every value can be overridden with an environment variable (e.g. $env:COREIOT_TOKEN="...")."""
import os

# Local MQTT broker (Mosquitto, docker compose up -d) that YoloUNO 2 connects to (env yolo1_sensor_wifi)
LOCAL_MQTT_HOST = os.getenv("LOCAL_MQTT_HOST", "localhost")
LOCAL_MQTT_PORT = int(os.getenv("LOCAL_MQTT_PORT", "1883"))
# Must match NODE_TOPIC_* in firmware/include/node_config.h
NODE_TOPIC_PREFIX = os.getenv("NODE_TOPIC_PREFIX", "smartdesk/actuator")
NODE_TIMEOUT_SEC = 10          # no telemetry for this long -> node shown offline
RELAY_COUNT = 4

# CoreIOT
COREIOT_HOST = os.getenv("COREIOT_HOST", "app.coreiot.io")
COREIOT_PORT = int(os.getenv("COREIOT_PORT", "1883"))
COREIOT_TOKEN = os.getenv("COREIOT_TOKEN", "PASTE_DEVICE_ACCESS_TOKEN")
# "device":  COREIOT_TOKEN belongs to the normal device "smart-desk-actuator"; the gateway speaks for it (T08).
# "gateway": COREIOT_TOKEN belongs to a device created with "Is gateway" ticked (e.g. "smart-desk-gateway");
#            the node is registered as a sub-device through the ThingsBoard Gateway API (T15).
COREIOT_MODE = os.getenv("COREIOT_MODE", "device").lower()
SUBDEVICE_NAME = os.getenv("SUBDEVICE_NAME", "smart-desk-actuator")
SUBDEVICE_TYPE = os.getenv("SUBDEVICE_TYPE", "yolo-uno-ble-node")
CLOUD_PUSH_SEC = 10            # periodic telemetry; relay changes and online/offline are pushed immediately

# Desk node (YoloUNO 1, firmware2): the gateway reads its state through the local web server (T07)
DESK_URL = os.getenv("DESK_URL", "http://smartdesk.local")   # or http://192.168.x.x
DESK_POLL_SEC = 3

# Monitoring and control UI of the gateway (T10)
WEB_HOST = "0.0.0.0"
WEB_PORT = int(os.getenv("WEB_PORT", "8080"))
