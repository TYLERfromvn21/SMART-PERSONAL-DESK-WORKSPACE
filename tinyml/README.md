# TinyML tu the ngoi (T04 + T05)

Muc tieu: phan loai 3 trang thai tu chuoi khoang cach sieu am + PIR (5 Hz, cua so 4 giay):
`good` (ngoi dung), `too_close` (ngoi qua gan), `absent` (vang mat).

## B1. Thu thap du lieu
```
cd firmware
pio run -e collect -t upload
pio device monitor        # thay dong "52.3,0" = khoang_cach,pir ; Ctrl+C de thoat
```
Cach 1 - Edge Impulse data forwarder:
```
npm install -g edge-impulse-cli
edge-impulse-data-forwarder      # chon cong COM, dat ten truc: dist,motion ; sample rate 5 Hz
```
Cach 2 - ghi CSV roi upload thu cong: `python collect_csv.py COM5 good 60`
Moi nhan (`good`, `too_close`, `absent`) thu >= 3-5 phut, thay doi tu the/vi tri tay mot chut.
Chup anh man hinh Edge Impulse + so mau de lam bang chung T05.

## B2. Train tren Edge Impulse
- Create impulse: Time series, window 4000 ms, stride 1000 ms, frequency 5 Hz, 2 truc (dist, motion).
- Processing block: Flatten (hoac Spectral features). Learning block: Classification (Keras).
- Train -> kiem tra Confusion matrix.
- Deployment -> **Arduino library** (.zip) -> Build.

## B3. Dua model vao firmware (T04)
1. Giai nen thu vien vao `firmware/lib/` (vd `firmware/lib/desk_posture_inferencing/`).
2. Sua `EI_HEADER` trong `firmware/include/config.h` thanh `<ten_project_inferencing.h>`.
3. Ten label tren Edge Impulse phai la `good`, `too_close`, `absent`.
4. `pio run -e yolo_uno_ei -t upload`.
5. Neu loi het bo nho flash: bo comment `board_build.partitions = default_8MB.csv` trong platformio.ini.

Khi chua co model, firmware van chay ban rule-based (nguong `TOO_CLOSE_CM`, `ABSENT_CM`).
