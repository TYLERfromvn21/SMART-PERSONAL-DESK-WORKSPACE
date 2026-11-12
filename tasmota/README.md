# Board relay ESP32-C3 (YD-ESP32-C3-4IN4OUT) chay Tasmota  ->  T01

## 1. Flash Tasmota
1. Cam USB vao board, giu nut BOOT (neu can) de vao che do nap.
2. Mo https://tasmota.github.io/install/ bang Chrome/Edge, chon **Tasmota32 C3** -> Install -> chon cong COM.
3. Ket noi WiFi AP `tasmota-xxxx`, nhap SSID/pass WiFi nha ban.

## 2. Cau hinh GPIO (Configure Module -> Module type: Generic ESP32-C3)
Template cua board (blakadder):
```json
{"NAME":"YD-ESP32-C3-4IN4OUT","GPIO":[32,33,0,0,224,225,226,227,34,35,0,0,0,0,0,0,0,0,0,0,0,0],"FLAG":0,"BASE":1}
```
(Dan vao Configure Other -> Template, tick Activate.)
Sau do trong **Configure Module** dat them:
- GPIO2  = `I2C SDA`
- GPIO3  = `I2C SCL`
(Kiem tra so do mach xem GPIO2/GPIO3 co duoc keo ra header khong; neu khong, dung 2 chan trong khac nhung phai la GPIO 'None' trong bang template.)

GPIO4-7 = Relay 1-4. Lam xong Save -> board khoi dong lai.

## 3. Noi cam bien I2C (T01)
DHT20 (module Ohstem) -> cap day Grove vao SDA/SCL/3V3/GND cua board.
Vao Tasmota Console go `I2CScan` -> phai thay dia chi **0x38**.
Trang chinh Tasmota se hien thi `AHT2x Temperature / Humidity` (chup anh lam bang chung T01).

> Luu y: chi co 1 DHT20. Khi test T01, rut DHT20 khoi YoloUNO cam sang board nay (hoac muon them 1 module AHT20/DHT20).

## 4. MQTT toi broker tren PC (Gateway)
IP PC chay Mosquitto vi du 192.168.1.10. Vao Console, dan:
```
Backlog MqttHost 192.168.1.10; MqttPort 1883; Topic deskrelay; FullTopic %prefix%/%topic%/; TelePeriod 10
```
Kiem tra tu PC:
```
mosquitto_sub -h localhost -t "tele/deskrelay/#" -v
mosquitto_pub -h localhost -t "cmnd/deskrelay/POWER1" -m ON
```
Relay 1 phai keu 'tach'. Topic `deskrelay` phai trung `TASMOTA_TOPIC` trong `gateway/config.py`.

## 5. Gan tai cho relay (goi y, dien ap thap)
| Relay | Tai |
|---|---|
| 1 | Den ban LED 5V/12V |
| 2 | Quat lon 5V/12V |
| 3 | Du phong |
| 4 | Du phong |
Khong dong cat dien 220V neu chua co nguoi co kinh nghiem kiem tra.
