"""Cấu hình Dashboard (N06). Có thể ghi đè bằng biến môi trường."""
import os

# Nguồn dữ liệu chính: Gateway (gateway/gateway.py) đã gom sẵn Tasmota + Desk Node
GATEWAY_URL = os.getenv("GATEWAY_URL", "http://localhost:8080")
# Dự phòng: nếu Gateway tắt thì đọc thẳng web server của Desk Node (chỉ có dữ liệu bàn học)
DESK_URL = os.getenv("DESK_URL", "http://smartdesk.local")

# Chế độ giả lập (không cần phần cứng):  MOCK=1 python app.py
MOCK = os.getenv("MOCK", "0") == "1"

DB_PATH = os.getenv("DB_PATH", "smartdesk_events.db")
WEB_HOST = "0.0.0.0"
WEB_PORT = int(os.getenv("WEB_PORT", "8090"))

POLL_SEC = 2          # chu kỳ lấy dữ liệu để phát hiện sự kiện
SAMPLE_SEC = 10       # chu kỳ lưu mẫu số liệu cho biểu đồ

# Ngưỡng phát hiện sự kiện
TEMP_HIGH = 30.0      # >= ngưỡng này: HIGH_TEMP
TEMP_OK = 28.5        # <= ngưỡng này: TEMP_NORMAL (trễ để tránh nhấp nháy)
DARK_LIGHT = 20       # < 20 %: DARK
BRIGHT_LIGHT = 30     # >= 30 %: BRIGHT
