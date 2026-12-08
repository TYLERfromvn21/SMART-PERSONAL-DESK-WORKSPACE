#include <Arduino.h>
#include <atomic>
#include <string.h>
#include <BLE2902.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include "config.h"
#include "ble_contract.h"
#include "ble_sender.h"

static BLECharacteristic* tx_characteristic = nullptr;
static std::atomic<bool> connected(false);

class SenderNotifyCallbacks : public BLECharacteristicCallbacks {
  void onStatus(BLECharacteristic*, Status status, uint32_t code) override {
    static uint32_t successful_notifies = 0;
    static uint32_t failed_notifies = 0;

    if (status == SUCCESS_NOTIFY) {
      successful_notifies++;
      if (successful_notifies % 25 == 1) {
        Serial.printf("[BLE] notify accepted count=%lu\n",
                      static_cast<unsigned long>(successful_notifies));
      }
      return;
    }

    failed_notifies++;
    if (failed_notifies == 1 || failed_notifies % 25 == 0) {
      Serial.printf("[BLE] notify status=%d code=%lu failures=%lu\n",
                    static_cast<int>(status), static_cast<unsigned long>(code),
                    static_cast<unsigned long>(failed_notifies));
    }
  }
};

class SenderServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer*) override {
    connected.store(true);
    Serial.println("[DBG] central connected"); // remove later
  }

  void onDisconnect(BLEServer*) override {
    connected.store(false);
    Serial.println("[DBG] central disconnected"); // remove later
    BLEDevice::startAdvertising();
  }
};

void ble_sender_begin() {
  BLEDevice::init(BLE_SENSOR_NAME);

  BLEServer* server = BLEDevice::createServer();
  server->setCallbacks(new SenderServerCallbacks());

  BLEService* service = server->createService(BLE_SENSOR_SERVICE_UUID);
  tx_characteristic = service->createCharacteristic(
      BLE_SENSOR_NOTIFY_UUID,
      BLECharacteristic::PROPERTY_NOTIFY);
  tx_characteristic->addDescriptor(new BLE2902());
  tx_characteristic->setCallbacks(new SenderNotifyCallbacks());
  service->start();

  BLEAdvertising* advertising = BLEDevice::getAdvertising();
  advertising->addServiceUUID(BLE_SENSOR_SERVICE_UUID);
  advertising->setScanResponse(true);
  advertising->start();
}

void ble_sender_send(const char* line) {
  static bool logged_disconnected = false;
  if (!connected.load()) {
    if (!logged_disconnected) {
      Serial.println("[BLE] send skipped: not connected");
      logged_disconnected = true;
    }
    return;
  }
  logged_disconnected = false;

  if (tx_characteristic == nullptr || line == nullptr) return;

  const size_t length = strlen(line);
  for (size_t offset = 0; offset < length && connected.load();) {
    uint8_t chunk[BLE_NOTIFY_CHUNK_BYTES];
    size_t chunk_length = length - offset;
    if (chunk_length > BLE_NOTIFY_CHUNK_BYTES) {
      chunk_length = BLE_NOTIFY_CHUNK_BYTES;
    }
    memcpy(chunk, line + offset, chunk_length);
    tx_characteristic->setValue(chunk, chunk_length);
    tx_characteristic->notify();
    offset += chunk_length;
    if (offset < length) vTaskDelay(pdMS_TO_TICKS(10));
  }
}
