# Dashboard sự kiện – N06 (Custom-designed dashboard able to detect and record events)

Trang web riêng (không dùng dashboard CoreIOT): **phát hiện** sự kiện từ dữ liệu cảm biến, **ghi lại** vào SQLite, **xem lại** có lọc/biểu đồ/xuất CSV.

```
Gateway (:8080 /api/state) ──poll 2s──> Detector (debounce + trễ) ──> SQLite (events, samples) ──> REST ──> Web (:8090)
```
Nếu Gateway tắt, dashboard tự đọc thẳng `http://smartdesk.local/api/state` của Desk Node (chỉ có dữ liệu bàn học).

## Chạy
```
cd dashboard
pip install -r requirements.txt
python app.py              # mở http://localhost:8090
```
Thử ngay không cần phần cứng (dữ liệu giả, chu kỳ ~4 phút có đủ tư thế/nóng/tối/nhắc nghỉ):
```
MOCK=1 python app.py       # Windows PowerShell:  $env:MOCK="1"; python app.py
```
Cấu hình trong `config.py` hoặc biến môi trường: `GATEWAY_URL`, `DESK_URL`, `WEB_PORT`, ngưỡng `TEMP_HIGH`, `DARK_LIGHT`…

Chạy offline (không cần Internet để tải Chart.js):
```
curl -L -o static/chart.umd.min.js https://cdn.jsdelivr.net/npm/chart.js@4.4.1/dist/chart.umd.min.js
```

## Sự kiện được phát hiện
| Loại | Mức | Điều kiện |
|---|---|---|
| `TOO_CLOSE` / `POSTURE_RECOVERED` | warning / info | tư thế chuyển sang/khỏi `too_close` |
| `SIT_START` / `SIT_END` | info | có/không còn người ngồi (kèm thời lượng phiên) |
| `BREAK_NEEDED` / `BREAK_TAKEN` | warning / info | `break_alert` bật/tắt |
| `HIGH_TEMP` / `TEMP_NORMAL` | critical / info | nhiệt độ ≥ 30 °C / ≤ 28.5 °C (có độ trễ) |
| `DARK` / `BRIGHT` | info | ánh sáng < 20 % / ≥ 30 % |
| `FAN_ON/OFF`, `RELAY_ON/OFF` | info | đổi trạng thái quạt / relay 1–4 |
| `DESK_/TASMOTA_/GATEWAY_ OFFLINE/ONLINE` | critical / info | mất/khôi phục kết nối |
Mỗi thay đổi phải ổn định 2–3 lần đọc liên tiếp mới ghi (chống nhiễu cảm biến).

## API
`GET /api/live` · `/api/events?hours=24&type=TOO_CLOSE,HIGH_TEMP&severity=warning&limit=100` · `/api/samples?minutes=60` · `/api/stats` · `/api/export.csv` · `POST /api/test_event` · `POST /api/control`
CSDL: file `smartdesk_events.db` (bảng `events`, `samples`) – có thể mở bằng DB Browser for SQLite để chụp bằng chứng.

## Bằng chứng N06 cho báo cáo
1. Ảnh dashboard: thống kê hôm nay + biểu đồ + nhật ký sự kiện.
2. Kịch bản test: đưa tay lại gần cảm biến siêu âm → `TOO_CLOSE`; hơ DHT20 → `HIGH_TEMP`; che quang trở → `DARK`; rút nguồn Desk Node → `DESK_OFFLINE`.
3. Ảnh bảng `events` trong SQLite và file CSV xuất ra.
4. Đặt ngưỡng nhắc nghỉ = 1 phút trong `firmware/include/config.h` (`POMODORO_MIN_DEFAULT`) khi quay demo `BREAK_NEEDED`.

## Cập nhật bảng tiêu chí
N05 (app mobile) → **N06**. Thư mục `mobile_app/` có thể bỏ khỏi repo hoặc ghi là phần mở rộng không tính điểm.
