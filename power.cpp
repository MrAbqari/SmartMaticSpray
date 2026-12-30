#include "power.h"
#include "wifi_manager.h"
#include "web_server.h"
#include "scheduler.h"
#include "battery.h"
#include "time_manager.h"
#include "spray.h"
#include <esp_wifi.h>
#include <esp_sleep.h>
#include <esp_task_wdt.h>

// =============================================================================
// Static member definitions
// =============================================================================
uint32_t PowerManager::_lastActivityMs  = 0;
bool     PowerManager::_wifiOn          = true;
uint32_t PowerManager::_lastWifiWakeMs  = 0;

// =============================================================================
// Public Methods
// =============================================================================

void PowerManager::init() {
    _lastActivityMs = millis();
    _lastWifiWakeMs = millis();
    _wifiOn = true;

    PowerMode mode = StorageManager::getSettings().powerMode;
    setMode(mode);
    Serial.printf("[Power] Init mode: %d\n", (int)mode);
}

void PowerManager::update(uint32_t now) {
    Settings& s = StorageManager::getSettings();

    // Auto-switch ke Max_Save jika baterai kritis
    if (BatteryMonitor::isCritical() && s.powerMode != PowerMode::MAX_SAVE) {
        Serial.println("[Power] Baterai kritis! Auto-switch ke Max_Save");
        s.powerMode = PowerMode::MAX_SAVE;
        StorageManager::saveSettings();
        setMode(PowerMode::MAX_SAVE);
    }

    switch (s.powerMode) {

        // ---------------------------------------------------------------------
        // ACTIVE — WiFi selalu ON, tidak ada power saving sama sekali
        // Konsumsi: ~80mA rata-rata
        // ---------------------------------------------------------------------
        case PowerMode::ACTIVE:
            // Tidak ada aksi — WiFi sudah diset WIFI_PS_NONE di setMode()
            break;

        // ---------------------------------------------------------------------
        // BALANCED — WiFi ON dengan Modem Sleep
        // CPU tetap jalan normal, hanya WiFi chip yang tidur di antara beacon
        // DTIM interval. Respons WiFi sedikit lebih lambat (~100ms) tapi
        // konsumsi turun dari ~80mA ke ~20mA.
        // Cocok untuk: pakai baterai tapi tetap butuh akses web responsif
        // ---------------------------------------------------------------------
        case PowerMode::BALANCED:
            // Modem Sleep sudah aktif via setMode() — tidak ada aksi tambahan.
            // WiFi tetap on, scheduler jalan normal.
            break;

        // ---------------------------------------------------------------------
        // MAX_SAVE — WiFi dimatikan total setelah timeout inaktivitas
        // CPU tetap jalan untuk scheduler, WiFi mati = hemat ~60mA
        // Konsumsi: ~5-10mA saat WiFi mati (CPU + periferals aktif)
        // Cocok untuk: baterai, akses web jarang, jadwal tetap berjalan
        // ---------------------------------------------------------------------
        case PowerMode::MAX_SAVE:
            // Jika scheduler sudah menyerahkan kontrol ke Provisioning/Hotspot,
            // jangan mencoba kembali ke STA secara otomatis.
            if (WiFiManager::getState() == WiFiState::PROVISIONING) {
                break;
            }
            if (_wifiOn) {
                uint32_t timeoutMs = (uint32_t)s.wifiTimeoutMin * 60000UL;
                // Jangan matikan WiFi jika sedang spray atau repeat masih pending
                // Biarkan user bisa monitoring via web selama siklus spray berlangsung
                if (SprayController::isSpraying() || ScheduleManager::isRepeatPending()) {
                    _lastActivityMs = now;  // perpanjang timeout
                    break;
                }
                if (now - _lastActivityMs > timeoutMs) {
                    Serial.printf("[Power] Tidak aktif %d menit, matikan WiFi\n",
                                  s.wifiTimeoutMin);
                    disableWifi();
                }
            } else {
                // Max_Save: WiFi tetap OFF pada kondisi idle.
                // Mulai persiapan maksimal 3 menit sebelum jadwal agar target kesiapan
                // tercapai paling lambat sekitar 1 menit sebelum jadwal.
                // startSTA() bersifat BLOCKING: fungsi kembali hanya setelah
                // koneksi berhasil atau perangkat masuk Provisioning Mode.
                uint32_t untilSpray = ScheduleManager::msUntilNextSpray();
                if (untilSpray <= POWER_WAKEUP_BEFORE_SPRAY_MS) {
                    Serial.printf("[Power] Jadwal berikutnya <= %lu detik — persiapan WiFi scheduler\n",
                                  untilSpray / 1000UL);
                    // WAJIB gunakan jalur scheduler-safe. Jangan panggil wakeWifi()
                    // di sini karena wakeWifi() adalah jalur normal yang boleh
                    // langsung fallback ke hotspot setelah retry sesi tersebut.
                    ensureWifiForSchedule();
                    // NTP + Web READY tetap menjadi gate final di Scheduler.
                } else if (!ScheduleManager::isRepeatPending()) {
                    enterLightSleep(500);
                }
            }
            break;
    }
}

void PowerManager::onWebActivity() {
    _lastActivityMs = millis();

    // Jika sedang Provisioning/Hotspot, jangan ganti kembali ke STA hanya
    // karena ada request Web App dari halaman provisioning.
    if (!_wifiOn && WiFiManager::getState() != WiFiState::PROVISIONING) {
        wakeWifi();
    }
}

void PowerManager::wakeWifi() {
    if (_wifiOn) return;

    // Jangan keluar dari Provisioning/Hotspot hanya karena ada permintaan
    // menyalakan WiFi biasa.
    if (WiFiManager::getState() == WiFiState::PROVISIONING) return;

    Serial.println("[Power] Menyalakan WiFi...");

    // startSTA() BLOCKING: jalur normal tetap mempertahankan fallback hotspot.
    WiFiManager::startSTA();

    _wifiOn = WiFiManager::isConnected();
    _lastActivityMs = millis();
    _lastWifiWakeMs = millis();

    if (_wifiOn) {
        // Setelah WiFi tersambung, waktu boleh dicoba sinkron. Scheduler tetap
        // melakukan gate NTP + Web READY sebelum spray.
        bool synced = TimeManager::syncFromNTP();
        if (synced) {
            Serial.println("[Power] WiFi + NTP siap setelah wake");
        } else {
            Serial.println("[Power] WiFi tersambung tetapi NTP gagal — jadwal tidak akan spray");
        }
        setMode(StorageManager::getSettings().powerMode);
    } else {
        Serial.println("[Power] Wake WiFi gagal");
    }
}

bool PowerManager::ensureWifiForSchedule() {
    if (WiFiManager::getState() == WiFiState::PROVISIONING) {
        Serial.println("[Power] Scheduler: Provisioning aktif, WiFi STA tidak dipaksa");
        return false;
    }

    if (WiFiManager::isConnected()) {
        _wifiOn = true;
        return true;
    }

    // Hindari menjalankan dua sesi koneksi scheduler berturut-turut hanya karena
    // evaluate() dan update() sama-sama berjalan setiap detik. Satu sesi sendiri
    // sudah berisi hingga WIFI_MAX_RETRIES percobaan.
    uint32_t now = millis();
    if (_lastWifiWakeMs != 0 &&
        (uint32_t)(now - _lastWifiWakeMs) < SCHEDULE_WIFI_RETRY_COOLDOWN_MS) {
        return false;
    }

    Serial.println("[Power] Scheduler meminta koneksi WiFi (tanpa fallback hotspot langsung)...");
    bool connected = WiFiManager::startSTAForSchedule();
    _wifiOn = connected;
    _lastWifiWakeMs = millis();
    if (connected) {
        _lastActivityMs = millis();
        setMode(StorageManager::getSettings().powerMode);
        Serial.println("[Power] Scheduler: WiFi connected");
    } else {
        _lastActivityMs = millis();
        Serial.println("[Power] Scheduler: WiFi belum tersedia, tidak ada spray");
    }
    return connected;
}

bool PowerManager::isWifiOn() {
    return _wifiOn;
}

PowerMode PowerManager::getMode() {
    return StorageManager::getSettings().powerMode;
}

void PowerManager::setMode(PowerMode m) {
    StorageManager::getSettings().powerMode = m;

    switch (m) {
        case PowerMode::ACTIVE:
            if (_wifiOn) esp_wifi_set_ps(WIFI_PS_NONE);
            Serial.println("[Power] Mode: Active (WiFi selalu on, no power save)");
            break;

        case PowerMode::BALANCED:
            if (_wifiOn) esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
            Serial.println("[Power] Mode: Balanced (Modem Sleep aktif)");
            break;

        case PowerMode::MAX_SAVE:
            if (_wifiOn) esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
            Serial.println("[Power] Mode: Max_Save (WiFi auto-off + Light Sleep)");
            break;
    }
}

// =============================================================================
// Private Methods
// =============================================================================

void PowerManager::enterLightSleep(uint32_t durationMs) {
    if (durationMs < 100) return;

    // Jangan light sleep jika sedang spray — motor harus tepat waktu
    if (SprayController::isSpraying()) return;

    // Reset watchdog sebelum sleep agar tidak trigger saat bangun
    esp_task_wdt_reset();

    // Set timer wakeup
    esp_sleep_enable_timer_wakeup((uint64_t)durationMs * 1000ULL);

    // Light sleep — CPU berhenti, timer + RTC tetap jalan
    // millis() akan dilanjutkan setelah bangun (tidak reset)
    esp_light_sleep_start();

    // Reset watchdog lagi setelah bangun
    esp_task_wdt_reset();
}

void PowerManager::disableWifi() {
    if (!_wifiOn) return;
    WebServer::resetNetworkReady();
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    _wifiOn = false;
    Serial.println("[Power] WiFi dimatikan + Web READY di-invalidasi");
}


