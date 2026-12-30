#include "time_manager.h"
#include <esp_task_wdt.h>
#include "wifi_manager.h"
#include "storage.h"
#include <LittleFS.h>
#include <ArduinoJson.h>

// =============================================================================
// Static member definitions
// =============================================================================
bool     TimeManager::_ntpSynced      = false;
bool     TimeManager::_clientSynced   = false;
bool     TimeManager::_flashLoaded    = false;
uint32_t TimeManager::_lastNTPSyncMs  = 0;
uint32_t TimeManager::_lastTimeSaveMs = 0;
uint8_t  TimeManager::_ntpFailCount   = 0;

// =============================================================================
// Public Methods
// =============================================================================

void TimeManager::init() {
    // Terapkan timezone dari settings ke sistem
    int8_t tz    = StorageManager::getSettings().tzOffset;
    long   tzSec = (long)tz * 3600L;
    configTime(tzSec, 0, NTP_SERVER_1, NTP_SERVER_2);

    // -------------------------------------------------------------------------
    // Langkah 1: Muat waktu terakhir dari flash (jaga jam tetap berjalan)
    // -------------------------------------------------------------------------
    if (loadTime()) {
        Serial.println("[Time] Waktu dimuat dari flash — jam langsung berjalan");
    } else {
        Serial.println("[Time] Tidak ada waktu tersimpan di flash");
    }

    // -------------------------------------------------------------------------
    // Langkah 2: Coba sync NTP jika WiFi sudah tersambung
    // -------------------------------------------------------------------------
    if (WiFiManager::isConnected()) {
        syncFromNTP();
    } else {
        Serial.println("[Time] WiFi tidak tersedia saat init, skip NTP");
    }
}

void TimeManager::update(uint32_t now) {
    // -------------------------------------------------------------------------
    // Re-sync NTP setiap 1 jam jika WiFi tersambung
    // -------------------------------------------------------------------------
    if (WiFiManager::isConnected() &&
        (now - _lastNTPSyncMs >= NTP_SYNC_INTERVAL_MS)) {
        syncFromNTP();
    }

    // -------------------------------------------------------------------------
    // Simpan unix timestamp ke flash setiap TIME_SAVE_INTERVAL_MS (default 1 menit)
    // Ini memastikan jam tidak balik ke epoch 1970 setelah restart/brownout.
    // Hanya simpan jika waktu sudah valid (unix > tahun 2020 = 1577836800)
    // -------------------------------------------------------------------------
    if (now - _lastTimeSaveMs >= TIME_SAVE_INTERVAL_MS) {
        _lastTimeSaveMs = now;
        uint32_t unix = getUnixTime();
        if (unix > 1577836800UL) {  // 2020-01-01 00:00:00 UTC
            saveTime();
        }
    }
}

bool TimeManager::syncFromNTP() {
    Serial.println("[Time] Mencoba sync NTP...");

    struct tm timeinfo;
    uint8_t attempts = 0;

    while (attempts < NTP_MAX_RETRIES) {
        // Batas tunggu per probe dibuat < watchdog window agar loopTask
        // tidak terkunci berlebihan saat NTP tidak tersedia. Retry tetap dilakukan.
        if (::getLocalTime(&timeinfo, 1000)) {
            _ntpSynced     = true;
            _clientSynced  = false;  // NTP lebih prioritas
            _flashLoaded   = false;
            _lastNTPSyncMs = millis();
            _ntpFailCount  = 0;

            char buf[32];
            strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &timeinfo);
            Serial.printf("[Time] NTP sync OK: %s\n", buf);

            // Langsung simpan ke flash setelah NTP berhasil
            saveTime();
            return true;
        }
        attempts++;
        Serial.printf("[Time] NTP percobaan %d gagal\n", attempts);
        esp_task_wdt_reset();
        for (uint8_t i = 0; i < 10; ++i) {
            esp_task_wdt_reset();
            delay(50);
        }
    }

    _ntpFailCount++;
    Serial.printf("[Time] NTP gagal setelah %d percobaan\n", NTP_MAX_RETRIES);
    return false;
}

void TimeManager::syncFromClient(uint32_t unixTs, int8_t tzOffset) {
    // Validasi timestamp — harus > 2020-01-01
    if (unixTs < 1577836800UL) {
        Serial.println("[Time] Client sync ditolak — timestamp tidak valid");
        return;
    }

    // Jika NTP baru saja sync (< 60 detik), abaikan client sync
    // agar tidak menimpa waktu NTP yang akurat
    uint32_t now = millis();
    if (_ntpSynced && (now - _lastNTPSyncMs < 60000UL)) {
        Serial.println("[Time] Client sync diabaikan — NTP baru saja sync");
        return;
    }

    // Update timezone jika berubah
    Settings& s = StorageManager::getSettings();
    bool tzChanged = (s.tzOffset != tzOffset);
    if (tzChanged) {
        s.tzOffset = tzOffset;
        StorageManager::saveSettings();
        long tzSec = (long)tzOffset * 3600L;
        configTime(tzSec, 0, NTP_SERVER_1, NTP_SERVER_2);
    }

    // Set waktu sistem dari browser
    struct timeval tv = { .tv_sec = (time_t)unixTs, .tv_usec = 0 };
    settimeofday(&tv, nullptr);

    _clientSynced = true;
    // Reset flag NTP agar isTimeSynced() tetap true via _clientSynced
    // (tidak perlu mengubah _ntpSynced — biarkan flag-nya sebagai riwayat)

    char buf[32];
    struct tm t = getLocalTime();
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &t);
    Serial.printf("[Time] Client sync OK: %s (tz=UTC%+d)\n", buf, tzOffset);

    // Simpan ke flash langsung
    saveTime();
}

void TimeManager::saveTime() {
    uint32_t unix = getUnixTime();
    if (unix < 1577836800UL) return;  // jangan simpan kalau belum valid

    StaticJsonDocument<64> doc;
    doc["unix"] = unix;
    // tz tidak disimpan di sini — settings.json adalah sumber kebenaran timezone

    String tmpPath = String(FILE_TIME_LAST) + FILE_TMP_SUFFIX;
    esp_task_wdt_reset();
    File f = LittleFS.open(tmpPath.c_str(), "w");
    if (!f) return;
    esp_task_wdt_reset();
    serializeJson(doc, f);
    esp_task_wdt_reset();
    f.close();
    esp_task_wdt_reset();

    if (LittleFS.exists(FILE_TIME_LAST)) {
        LittleFS.remove(FILE_TIME_LAST);
        esp_task_wdt_reset();
    }
    LittleFS.rename(tmpPath.c_str(), FILE_TIME_LAST);
    esp_task_wdt_reset();
}

bool TimeManager::loadTime() {
    if (!LittleFS.exists(FILE_TIME_LAST)) return false;

    File f = LittleFS.open(FILE_TIME_LAST, "r");
    if (!f) return false;

    StaticJsonDocument<64> doc;
    DeserializationError err = deserializeJson(doc, f);
    f.close();
    if (err) return false;

    uint32_t unix = doc["unix"] | (uint32_t)0;

    if (unix < 1577836800UL) return false;  // data tidak valid (sebelum 2020)

    // Gunakan timezone dari settings (sumber kebenaran), bukan dari file time
    // File time hanya menyimpan tz sebagai backup, settings.json yang utama
    int8_t tz = StorageManager::getSettings().tzOffset;
    long tzSec = (long)tz * 3600L;
    configTime(tzSec, 0, NTP_SERVER_1, NTP_SERVER_2);

    // Set waktu sistem
    struct timeval tv = { .tv_sec = (time_t)unix, .tv_usec = 0 };
    settimeofday(&tv, nullptr);

    _flashLoaded  = true;
    // Waktu flash hanya menjadi referensi jam saat WiFi belum tersedia.
    // Jangan menganggapnya sebagai sinkronisasi yang memenuhi syarat spray.
    _clientSynced = false;

    char buf[32];
    struct tm t = getLocalTime();
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &t);
    Serial.printf("[Time] Waktu dari flash: %s (tz=UTC%+d)\n", buf, tz);
    return true;
}

struct tm TimeManager::getLocalTime() {
    struct tm timeinfo = {};
    ::getLocalTime(&timeinfo, 1000);
    return timeinfo;
}

uint32_t TimeManager::getUnixTime() {
    return (uint32_t)time(nullptr);
}

bool TimeManager::isNTPSynced() {
    return _ntpSynced;
}

bool TimeManager::isTimeSynced() {
    // Flash-loaded time bukan "sudah tersinkron". Spray otomatis wajib
    // menunggu NTP atau Client_Time_Sync.
    return _ntpSynced || _clientSynced;
}
