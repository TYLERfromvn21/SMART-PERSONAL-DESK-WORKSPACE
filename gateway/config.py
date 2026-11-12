"""Cau hinh Gateway. Co the ghi de bang bien moi truong (vd: set COREIOT_TOKEN=xxx)."""
import os

# MQTT broker cuc bo (Mosquitto) - noi board Tasmota ket noi vao
LOCAL_MQTT_HOST = os.getenv("LOCAL_MQTT_HOST", "localhost")
LOCAL_MQTT_PORT = int(os.getenv("LOCAL_MQTT_PORT", "1883"))
TASMOTA_TOPIC = os.getenv("TASMOTA_TOPIC", "deskrelay")      # phai trung voi 'Topic' tren Tasmota

# CoreIOT - dung token cua thiet bi "smart-desk-actuator" (dai dien cho board relay Tasmota)
COREIOT_HOST = os.getenv("COREIOT_HOST", "app.coreiot.io")
COREIOT_PORT = int(os.getenv("COREIOT_PORT", "1883"))
COREIOT_TOKEN = os.getenv("COREIOT_TOKEN", "PASTE_ACTUATOR_DEVICE_ACCESS_TOKEN")

# Desk Node (YoloUNO) - Gateway doc trang thai qua web server cua no de gop du lieu
DESK_URL = os.getenv("DESK_URL", "http://smartdesk.local")   # hoac http://192.168.x.x
DESK_POLL_SEC = 3

# Giao dien giam sat/dieu khien cua Gateway (T10)
WEB_HOST = "0.0.0.0"
WEB_PORT = int(os.getenv("WEB_PORT", "8080"))
CLOUD_PUSH_SEC = 10          # day telemetry len CoreIOT moi 10s (va ngay khi relay doi trang thai)
