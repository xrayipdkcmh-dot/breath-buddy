// Breath Buddy - abdominal breathing belt firmware
// Board : ESP32-C3 Super Mini (Arduino IDE, esp32 core by Espressif 3.x)
// Sensor: S-type load cell (5 kg) in the belt + HX711 module
// Sends the raw belt-tension value over Bluetooth LE (10 or 80 times per
// second, set by the HX711 module's RATE pin; most modules are fixed at 10).
// The app only uses the change in tension, so no calibration is needed.

#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLE2902.h>

#define PIN_OUT 4   // HX711 DT (data)
#define PIN_SCK 5   // HX711 SCK (clock)
#define PIN_LED 8   // on-board LED (lights when pin is LOW)

#define DEVICE_NAME   "BreathBelt"
#define SERVICE_UUID  "6e0f0001-b5a3-4c3e-9f1a-62b7a1b2c3d4"
#define TENSION_UUID "6e0f0002-b5a3-4c3e-9f1a-62b7a1b2c3d4"

BLECharacteristic *tensionChar = nullptr;
volatile bool connected = false;

class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer *s) override { connected = true; }
  void onDisconnect(BLEServer *s) override {
    connected = false;
    BLEDevice::startAdvertising();   // let the app reconnect
  }
};

// Reads one 24-bit sample from the HX711.
// 24 data clocks + 1 extra clock = 25 -> next conversion is channel A,
// gain 128 (the load cell input).
bool readHX711(int32_t &value) {
  if (digitalRead(PIN_OUT) == HIGH) return false;   // conversion not ready
  uint32_t raw = 0;
  noInterrupts();                                   // SCK must not stay HIGH > 50 us
  for (int i = 0; i < 24; i++) {
    digitalWrite(PIN_SCK, HIGH); delayMicroseconds(1);
    raw = (raw << 1) | (uint32_t)digitalRead(PIN_OUT);
    digitalWrite(PIN_SCK, LOW);  delayMicroseconds(1);
  }
  digitalWrite(PIN_SCK, HIGH); delayMicroseconds(1);  // 25th clock
  digitalWrite(PIN_SCK, LOW);  delayMicroseconds(1);
  interrupts();
  if (raw & 0x800000) raw |= 0xFF000000;            // sign-extend 24 -> 32 bit
  value = (int32_t)raw;
  return true;
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_OUT, INPUT);
  pinMode(PIN_SCK, OUTPUT);
  digitalWrite(PIN_SCK, LOW);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);                      // LED off

  BLEDevice::init(DEVICE_NAME);
  BLEServer *server = BLEDevice::createServer();
  server->setCallbacks(new ServerCallbacks());
  BLEService *service = server->createService(SERVICE_UUID);
  tensionChar = service->createCharacteristic(
      TENSION_UUID,
      BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  tensionChar->addDescriptor(new BLE2902());
  service->start();

  BLEAdvertising *adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(SERVICE_UUID);
  adv->setScanResponse(true);
  BLEDevice::startAdvertising();
  Serial.println("BreathBelt ready");
}

void loop() {
  int32_t value;
  if (readHX711(value)) {
    Serial.println(value);                          // view in Arduino Serial Plotter
    tensionChar->setValue((uint8_t *)&value, 4);   // 4 bytes, little-endian int32
    if (connected) tensionChar->notify();
  }
  // LED: solid when connected, slow blink while waiting for the app
  digitalWrite(PIN_LED, connected ? LOW : ((millis() / 500) % 2 ? LOW : HIGH));
  delay(2);
}
