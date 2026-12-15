/*
 * Test Board ESP32 DevKit V1 - Proyek Smart Navigasi
 *
 * Yang dites oleh kode ini (tanpa perlu install library tambahan):
 * 1. Komunikasi Serial (cek info chip, RAM, Flash, dan MAC BLE)
 * 2. LED Bawaan (GPIO 2) berkedip tiap 1 detik
 * 3. Tombol BOOT bawaan (GPIO 0) untuk tes input GPIO
 * 4. Bluetooth Low Energy (BLE) memancarkan nama "SmartNav-Test"
 *    supaya bisa dicek dari HP Android bahwa radio Bluetooth normal.
 */

#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>

#define LED_PIN      2   // LED biru bawaan ESP32 DevKit V1
#define BOOT_BTN_PIN 0   // Tombol BOOT bawaan ESP32 DevKit V1 (Active LOW)
#define SERVICE_UUID "4fafc201-1fb5-459e-8fcc-c5c9c331914b"

bool deviceConnected = false;
bool restartAdvertising = false;
unsigned long lastBlinkTime = 0;
bool ledState = false;
bool lastBtnState = HIGH;

class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* pServer) {
    deviceConnected = true;
    Serial.println("[BLE] HP berhasil terhubung!");
  }

  void onDisconnect(BLEServer* pServer) {
    deviceConnected = false;
    restartAdvertising = true;
    Serial.println("[BLE] HP terputus. Memulai ulang advertising...");
  }
};

void setup() {
  Serial.begin(115200);
  delay(1000);  // Beri waktu agar Serial Monitor siap

  pinMode(LED_PIN, OUTPUT);
  pinMode(BOOT_BTN_PIN, INPUT_PULLUP);

  Serial.println();
  Serial.println("========================================");
  Serial.println("   TES BOARD ESP32 DEVKIT V1 DIMULAI    ");
  Serial.println("========================================");

  // 1. Info Hardware ESP32
  Serial.printf("Chip Model   : %s (Rev %d)\n", ESP.getChipModel(), ESP.getChipRevision());
  Serial.printf("Jumlah Core  : %d\n", ESP.getChipCores());
  Serial.printf("CPU Freq     : %d MHz\n", ESP.getCpuFreqMHz());
  Serial.printf("Flash Size   : %.2f MB\n", ESP.getFlashChipSize() / (1024.0 * 1024.0));
  Serial.printf("Free Heap    : %u bytes\n", ESP.getFreeHeap());

  // 2. Tes Bluetooth Low Energy (BLE)
  Serial.println("----------------------------------------");
  Serial.println("[BLE] Menyalakan Bluetooth...");
  BLEDevice::init("SmartNav-Test");

  BLEServer* pServer = BLEDevice::createServer();
  pServer->setCallbacks(new ServerCallbacks());

  BLEService* pService = pServer->createService(SERVICE_UUID);
  pService->start();

  BLEAdvertising* pAdvertising = BLEDevice::getAdvertising();
  pAdvertising->addServiceUUID(SERVICE_UUID);
  pAdvertising->setScanResponse(true);
  pAdvertising->setMinPreferred(0x06);
  pAdvertising->setMinPreferred(0x12);
  BLEDevice::startAdvertising();

  Serial.printf("[BLE] Aktif! Nama: SmartNav-Test | MAC: %s\n",
                BLEDevice::getAddress().toString().c_str());
  Serial.println("      Coba scan Bluetooth di HP Android kamu.");
  Serial.println("----------------------------------------");
  Serial.println("Tes berjalan:");
  Serial.println("- LED biru (GPIO 2) berkedip tiap 1 detik.");
  Serial.println("- Tekan tombol BOOT di board untuk tes input.");
  Serial.println("========================================\n");
}

void loop() {
  unsigned long now = millis();

  // Mulai ulang BLE advertising dari loop setelah HP terputus
  if (restartAdvertising) {
    restartAdvertising = false;
    delay(500);
    BLEDevice::startAdvertising();
  }

  // 1. Kedipkan LED bawaan (tiap 1 detik jika standby, cepat 200ms jika HP connect)
  unsigned long blinkInterval = deviceConnected ? 200 : 1000;
  if (now - lastBlinkTime >= blinkInterval) {
    lastBlinkTime = now;
    ledState = !ledState;
    digitalWrite(LED_PIN, ledState);
  }

  // 2. Cek tombol BOOT (GPIO 0)
  bool btnState = digitalRead(BOOT_BTN_PIN);
  if (btnState == LOW && lastBtnState == HIGH) {
    Serial.printf("[TOMBOL] Tombol BOOT ditekan! (Uptime: %lu detik | Free RAM: %u bytes)\n",
                  now / 1000, ESP.getFreeHeap());
    delay(50);  // Debounce sederhana
  }
  lastBtnState = btnState;
}
