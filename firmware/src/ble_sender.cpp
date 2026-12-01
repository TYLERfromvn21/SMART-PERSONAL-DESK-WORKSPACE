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

class SenderServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer*) override {
    connected.store(true);
  }

  void onDisconnect(BLEServer*) override {
    connected.store(false);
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
  service->start();

  BLEAdvertising* advertising = BLEDevice::getAdvertising();
  advertising->addServiceUUID(BLE_SENSOR_SERVICE_UUID);
  advertising->setScanResponse(true);
  advertising->start();
}

void ble_sender_send(const char* line) {
  if (!connected.load() || tx_characteristic == nullptr || line == nullptr) return;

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
