// =============================================================================
// SmartMaticSpray.ino — Firmware Utama Smart Matic Spray
// =============================================================================
// Target  : ESP32-C3 Dev Module
// IDE     : Arduino IDE 2.x
// CPU     : 80 MHz
// Flash   : 4MB, Partition: Default 4MB with spiffs
// Upload  : 921600 baud
//
// Library yang dibutuhkan (install via Arduino Library Manager):
//   - ESPAsyncWebServer (ESP32Async)
//   - AsyncTCP (ESP32Async)
//   - ArduinoJson by Benoit Blanchon (v6.x)
//
// Library built-in (tidak perlu install):
//   - LittleFS (ESP32 Arduino Core)
//   - WiFi (ESP32 Arduino Core)
//   - mbedtls (ESP32 Arduino Core)
//   - esp_task_wdt (ESP32 Arduino Core)
//
// ⚠️  SEBELUM UPLOAD: Salin .env.example -> .env, isi kredensial Anda, lalu
//     jalankan generate_secrets.ps1 (atau salin secrets.example.h -> secrets.h)!
// =============================================================================

#include <Arduino.h>
#include <LittleFS.h>
#include <esp_task_wdt.h>

#include "config.h"
#include "storage.h"
#include "wifi_manager.h"
#include "web_server.h"
#include "spray.h"
#include "battery.h"
#include "refill.h"
#include "time_manager.h"
#include "scheduler.h"
#include "led.h"
#include "power.h"
#include "button.h"

// =============================================================================
// Global flag untuk LED indicator (Web App aktif)
// Didefinisikan di web_server.cpp, di-extern di sini
// =============================================================================
extern volatile bool gWebAppActive;

// Timestamp terakhir Web App aktif (untuk reset flag setelah 2 detik)
static uint32_t _webActiveMs = 0;

// =============================================================================
// Timing tracker untuk cooperative scheduler
// =============================================================================
static uint32_t _lastBatteryMs   = 0;
static uint32_t _lastScheduleMs  = 0;
static uint32_t _lastButtonMs    = 0;
static uint32_t _lastPowerMs     = 0;
static uint32_t _lastTimeMs      = 0;

// =============================================================================
// setup()
// =============================================================================
void setup() {
    // Inisialisasi Serial untuk debug
    Serial.begin(115200);
    delay(200);
    Serial.println("\n\n=== Smart Matic Spray v" FIRMWARE_VERSION " ===");
    Serial.println("[Boot] Memulai inisialisasi...");

    // Set CPU frequency ke 80 MHz untuk hemat daya
    setCpuFrequencyMhz(CPU_FREQ_MHZ);
    Serial.printf("[Boot] CPU: %d MHz\n", getCpuFrequencyMhz());

    // Watchdog Timer — di ESP32 Arduino Core 3.x sudah diinisialisasi otomatis
    // Cukup tambahkan task ini ke watchdog dan reset di loop()
    esp_task_wdt_add(NULL);
    Serial.printf("[Boot] Watchdog aktif\n");

    // Inisialisasi LittleFS
    if (!StorageManager::begin()) {
        Serial.println("[Boot] FATAL: LittleFS gagal! Restart...");
        delay(3000);
        ESP.restart();
    }

    // Muat semua data dari flash
    StorageManager::loadAll();
    Serial.println("[Boot] Data dimuat dari flash");

    // Inisialisasi komponen hardware
    SprayController::init();
    BatteryMonitor::init();
    ButtonHandler::init();
    LEDController::init();

    // Register route Web Server terlebih dahulu. Listener port 80 baru dibuka
    // setelah WiFi STA benar-benar tersambung.
    WebServer::init();

    // Inisialisasi WiFi (pilih mode otomatis). Jika STA berhasil,
    // WiFiManager akan meminta WebServer menyiapkan listener HTTP.
    WiFiManager::init();

    // Pastikan listener HTTP sudah dibuat jika WiFi STA sudah tersambung.
    // JANGAN lakukan health probe di setup(): AsyncWebServer perlu loop/background
    // task berjalan agar request /health dapat diproses. Probe readiness dilakukan
    // setelah masuk loop utama.
    WebServer::ensureServerStarted();

    // Inisialisasi Time Manager (NTP jika WiFi tersedia)
    TimeManager::init();

    // Inisialisasi Power Manager
    PowerManager::init();

    Serial.println("[Boot] Inisialisasi selesai, masuk loop utama");
    Serial.printf("[Boot] Free heap: %d bytes\n", ESP.getFreeHeap());
}

// =============================================================================
// loop() — Task Scheduler (millis-based; koneksi WiFi sengaja blocking)
// =============================================================================
void loop() {
    // Reset watchdog setiap iterasi
    esp_task_wdt_reset();

    uint32_t now = millis();

    // -------------------------------------------------------------------------
    // 1. LED Controller — setiap iterasi (non-blocking FSM)
    // -------------------------------------------------------------------------
    LEDController::update(now);

    // -------------------------------------------------------------------------
    // 2. Spray Controller — setiap iterasi (motor timer)
    // -------------------------------------------------------------------------
    SprayController::update(now);

    // -------------------------------------------------------------------------
    // 3. Button Handler — setiap 50ms
    // -------------------------------------------------------------------------
    if (now - _lastButtonMs >= 50) {
        _lastButtonMs = now;
        ButtonHandler::check(now);
    }

    // -------------------------------------------------------------------------
    // 4. Battery Monitor — setiap 60 detik
    // -------------------------------------------------------------------------
    if (now - _lastBatteryMs >= BATT_UPDATE_MS) {
        _lastBatteryMs = now;
        BatteryMonitor::update(now);

        // Auto-switch ke Max_Save jika baterai kritis (ditangani di PowerManager)
    }

    // -------------------------------------------------------------------------
    // 5. Schedule Manager — setiap 1 detik
    // -------------------------------------------------------------------------
    if (now - _lastScheduleMs >= 1000) {
        _lastScheduleMs = now;
        ScheduleManager::evaluate(now);
    }

    // -------------------------------------------------------------------------
    // 6. WiFi Manager — cek koneksi setiap iterasi loop
    // Jika koneksi terputus, reconnect dilakukan secara BLOCKING.
    // Jika seluruh percobaan gagal, alur Provisioning/Hotspot tetap berlaku.
    // -------------------------------------------------------------------------
    WiFiManager::checkReconnect(now);

    // -------------------------------------------------------------------------
    // 7. Power Manager — setiap 1 detik
    // -------------------------------------------------------------------------
    if (now - _lastPowerMs >= 1000) {
        _lastPowerMs = now;
        PowerManager::update(now);
    }

    // -------------------------------------------------------------------------
    // 8. Time Manager — simpan waktu ke flash tiap 1 menit, re-sync NTP tiap 1 jam
    // update() sudah punya throttle internal, cukup panggil setiap 1 detik
    // -------------------------------------------------------------------------
    if (now - _lastTimeMs >= 1000) {
        _lastTimeMs = now;
        TimeManager::update(now);
    }

    // -------------------------------------------------------------------------
    // 9. Reset gWebAppActive setelah 2 detik tidak ada request
    // -------------------------------------------------------------------------
    if (gWebAppActive) {
        _webActiveMs = now;
        gWebAppActive = false;
    }
    if (now - _webActiveMs > 2000) {
        gWebAppActive = false;
    }

    // -------------------------------------------------------------------------
    // Yield untuk background tasks (WiFi stack, dll.)
    // -------------------------------------------------------------------------
    yield();
}
