#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <vector>
#include "config.h"

// =============================================================================
// Data Models
// =============================================================================

enum class PowerMode { ACTIVE, BALANCED, MAX_SAVE };

enum class ScheduleStatus { ACTIVE, SKIP_ONCE, SCHED_DISABLED };

struct ScheduleEntry {
    String   id;                        // UUID v4
    String   label;                     // Nama jadwal (max 32 char)
    uint8_t  days[7];                   // days[0]=Minggu ... days[6]=Sabtu (1=aktif)
    uint8_t  startHour, startMin;       // Jam mulai Active_Window
    uint8_t  endHour,   endMin;         // Jam selesai Active_Window
    uint16_t intervalMin;               // Interval semprot (menit)
    ScheduleStatus status;
    int32_t  lastSprayMin = -1;         // Menit terakhir spray (runtime, tidak disimpan ke flash)
                                        // Format: hour*60+min. -1 = belum pernah spray sesi ini
};

struct Settings {
    bool      master          = false;
    uint16_t  sprayMs         = SPRAY_DURATION_DEFAULT_MS;
    PowerMode powerMode       = PowerMode::BALANCED;
    uint8_t   wifiTimeoutMin  = POWER_WIFI_TIMEOUT_DEFAULT_MIN;
    int8_t    tzOffset        = NTP_TIMEZONE_DEFAULT;
    bool      diEnabled       = false;
    uint16_t  diIntervalMin   = DEFAULT_INTERVAL_MIN;
    bool      ntpSynced       = false;  // runtime flag, tidak di-persist
    String    apSsid          = AP_SSID;
    String    apPassword      = AP_PASSWORD;
    uint8_t   sprayRepeat     = 1;      // Jumlah semprot per siklus (1–5)
    // Jarak antar spray di-fix 8 detik (tidak perlu diatur user)
};

struct RefillData {
    uint16_t capacityMl  = REFILL_ML_LARGE;
    uint16_t maxSprays   = 1875;
    uint32_t sprayCount  = 0;
};

struct ActivityEntry {
    uint32_t ts;    // Unix timestamp
    String   src;   // "manual" / "schedule:Label" / "default_interval"
};

struct ActivityLog {
    ActivityEntry entries[ACTIVITY_LOG_MAX_ENTRIES];
    uint8_t  head  = 0;
    uint16_t count = 0;
};

struct WifiCredentials {
    String ssid;
    String password;
    bool   valid = false;
};

// =============================================================================
// StorageManager
// =============================================================================

class StorageManager {
public:
    // Inisialisasi LittleFS
    static bool begin();

    // Muat semua data dari flash (dipanggil saat boot)
    static bool loadAll();

    // Simpan settings ke /settings.json (atomic write)
    static bool saveSettings();

    // Simpan WiFi credentials ke /wifi.json (atomic write)
    static bool saveWifi(const String& ssid, const String& password);

    // Hapus WiFi credentials
    static bool clearWifi();

    // Baca WiFi credentials — kembalikan true jika SSID tidak kosong
    static bool loadWifi(String& ssid, String& password);

    // Simpan semua schedule entries ke /schedules.json (atomic write, max 10 entri)
    static bool saveSchedules();

    // Simpan refill data ke /refill.json (atomic write)
    static bool saveRefill();

    // Tambah entri ke activity log (circular buffer 50 entri), simpan ke flash
    static bool appendActivityLog(uint32_t ts, const String& src);

    // Hapus semua activity log dari RAM dan flash
    static bool clearActivityLog();

    // Guard slot jadwal terakhir yang sudah dikunci sebelum motor ON.
    // Dipersist agar reset/power-drop setelah motor mulai tidak mengulang slot yang sama.
    static bool saveLastScheduledSlot(int64_t slot);
    static int64_t loadLastScheduledSlot();

    // Accessor ke data global
    static Settings&                   getSettings();
    static std::vector<ScheduleEntry>& getSchedules();
    static RefillData&                 getRefill();
    static ActivityLog&                getActivityLog();

    // Hash password menggunakan SHA-256 (mbedtls built-in ESP32 SDK)
    // Mengembalikan hex string 64 karakter
    static String hashPassword(const String& password);

    // Verifikasi password terhadap hash SHA-256 tersimpan
    static bool verifyPassword(const String& password, const String& hash);

    // Simpan hash password Web App ke /auth.json (atomic write)
    static bool savePasswordHash(const String& hash);

    // Muat hash password Web App dari /auth.json
    // Jika file tidak ada, hash password default dari config.h dan simpan
    static String loadPasswordHash();

private:
    // Atomic write: tulis ke path+".tmp" → rename ke path
    static bool writeJsonFile(const char* path, const JsonDocument& doc);

    // Baca dan parse JSON dari file; kembalikan false jika tidak ada atau corrupt
    static bool readJsonFile(const char* path, JsonDocument& doc);

    static Settings                   _settings;
    static std::vector<ScheduleEntry> _schedules;
    static RefillData                 _refill;
    static ActivityLog                _activityLog;
};
