#include "storage.h"
#include <esp_task_wdt.h>
#include <mbedtls/md.h>

// =============================================================================
// Static member definitions
// =============================================================================
Settings                   StorageManager::_settings;
std::vector<ScheduleEntry> StorageManager::_schedules;
RefillData                 StorageManager::_refill;
ActivityLog                StorageManager::_activityLog;

// =============================================================================
// Public Methods
// =============================================================================

bool StorageManager::begin() {
    // format=true: format LittleFS jika mount gagal (pertama kali atau corrupt)
    if (!LittleFS.begin(true)) {
        Serial.println("[Storage] FATAL: LittleFS tidak dapat diinisialisasi");
        return false;
    }
    Serial.println("[Storage] LittleFS OK");
    return true;
}

// -----------------------------------------------------------------------------
// loadAll() — muat semua file JSON saat boot, gunakan defaults jika tidak ada
// -----------------------------------------------------------------------------
bool StorageManager::loadAll() {
    // ---- Settings (/settings.json) ----
    {
        StaticJsonDocument<512> doc;
        if (readJsonFile(FILE_SETTINGS, doc)) {
            _settings.master         = doc["master"]           | false;
            _settings.sprayMs        = doc["spray_ms"]         | (uint16_t)SPRAY_DURATION_DEFAULT_MS;
            _settings.wifiTimeoutMin = doc["wifi_timeout_min"] | (uint8_t)POWER_WIFI_TIMEOUT_DEFAULT_MIN;
            _settings.tzOffset       = doc["tz_offset"]        | (int8_t)NTP_TIMEZONE_DEFAULT;
            _settings.diEnabled      = doc["di_enabled"]       | false;
            _settings.diIntervalMin  = doc["di_interval_min"]  | (uint16_t)DEFAULT_INTERVAL_MIN;
            _settings.apSsid         = doc["ap_ssid"]          | AP_SSID;
            _settings.apPassword     = doc["ap_password"]      | AP_PASSWORD;
            _settings.sprayRepeat    = doc["spray_repeat"]     | (uint8_t)1;
            // ntpSynced adalah runtime flag — selalu mulai false saat boot
            _settings.ntpSynced      = false;

            const char* pm = doc["power_mode"] | "balanced";
            if      (strcmp(pm, "active")   == 0) _settings.powerMode = PowerMode::ACTIVE;
            else if (strcmp(pm, "max_save") == 0) _settings.powerMode = PowerMode::MAX_SAVE;
            else                                   _settings.powerMode = PowerMode::BALANCED;

            // Validasi range
            _settings.sprayMs        = constrain(_settings.sprayMs,
                                                  (uint16_t)SPRAY_DURATION_MIN_MS,
                                                  (uint16_t)SPRAY_DURATION_MAX_MS);
            _settings.diIntervalMin  = constrain(_settings.diIntervalMin,
                                                  (uint16_t)INTERVAL_MIN_MINUTES,
                                                  (uint16_t)INTERVAL_MAX_MINUTES);
            _settings.wifiTimeoutMin = constrain(_settings.wifiTimeoutMin,
                                                  (uint8_t)POWER_WIFI_TIMEOUT_MIN_MIN,
                                                  (uint8_t)POWER_WIFI_TIMEOUT_MAX_MIN);
            // Validasi AP credentials
            if (_settings.apSsid.isEmpty()) _settings.apSsid = AP_SSID;
            if (_settings.apPassword.length() > 0 && _settings.apPassword.length() < 8)
                _settings.apPassword = AP_PASSWORD;
            // Validasi sprayRepeat dan sprayRepeatSec
            _settings.sprayRepeat    = constrain(_settings.sprayRepeat, (uint8_t)1, (uint8_t)5);
            Serial.println("[Storage] settings.json dimuat");
        } else {
            Serial.println("[Storage] settings.json tidak ada, gunakan default");
        }
    }

    // ---- Schedules (/schedules.json) ----
    {
        _schedules.clear();
        // DynamicJsonDocument karena ukuran bervariasi (max 10 entri × ~200 byte)
        DynamicJsonDocument doc(4096);
        if (readJsonFile(FILE_SCHEDULES, doc)) {
            JsonArray arr = doc.as<JsonArray>();
            for (JsonObject obj : arr) {
                if (_schedules.size() >= SCHEDULE_MAX_ENTRIES) break;

                ScheduleEntry e;
                e.id          = obj["id"]           | "";
                e.label       = obj["label"]         | "";
                e.intervalMin = obj["interval_min"]  | (uint16_t)DEFAULT_INTERVAL_MIN;
                e.intervalMin = constrain(e.intervalMin,
                                          (uint16_t)INTERVAL_MIN_MINUTES,
                                          (uint16_t)INTERVAL_MAX_MINUTES);

                // Parse days array: [0..6] → days[d]=1
                memset(e.days, 0, sizeof(e.days));
                JsonArray days = obj["days"];
                for (int d : days) {
                    if (d >= 0 && d <= 6) e.days[d] = 1;
                }

                // Parse start/end "HH:MM"
                const char* start = obj["start"] | "00:00";
                const char* end   = obj["end"]   | "23:59";
                sscanf(start, "%hhu:%hhu", &e.startHour, &e.startMin);
                sscanf(end,   "%hhu:%hhu", &e.endHour,   &e.endMin);

                // Validasi jam (0–23) dan menit (0–59)
                e.startHour = min(e.startHour, (uint8_t)23);
                e.startMin  = min(e.startMin,  (uint8_t)59);
                e.endHour   = min(e.endHour,   (uint8_t)23);
                e.endMin    = min(e.endMin,     (uint8_t)59);

                // Parse status
                const char* st = obj["status"] | "active";
                if      (strcmp(st, "skip_once") == 0) e.status = ScheduleStatus::SKIP_ONCE;
                else if (strcmp(st, "disabled")  == 0) e.status = ScheduleStatus::SCHED_DISABLED;
                else                                    e.status = ScheduleStatus::ACTIVE;

                // Truncate label jika melebihi batas
                if (e.label.length() > SCHEDULE_LABEL_MAX_LEN)
                    e.label = e.label.substring(0, SCHEDULE_LABEL_MAX_LEN);

                _schedules.push_back(e);
            }
        }
        Serial.printf("[Storage] %d jadwal dimuat\n", (int)_schedules.size());
    }

    // ---- Refill (/refill.json) ----
    {
        StaticJsonDocument<128> doc;
        if (readJsonFile(FILE_REFILL, doc)) {
            _refill.capacityMl = doc["capacity_ml"] | (uint16_t)REFILL_ML_LARGE;
            _refill.maxSprays  = doc["max_sprays"]  | (uint16_t)1875;
            _refill.sprayCount = doc["spray_count"] | (uint32_t)0;
            Serial.printf("[Storage] refill dimuat: %u/%u semprot\n",
                          _refill.sprayCount, _refill.maxSprays);
        } else {
            Serial.println("[Storage] refill.json tidak ada, gunakan default");
        }
    }

    // ---- Schedule Guard (/schedule_guard.json) ----
    {
        int64_t slot = loadLastScheduledSlot();
        if (slot >= 0) {
            Serial.printf("[Storage] Schedule guard dimuat: slot %lld\n", (long long)slot);
        } else {
            Serial.println("[Storage] Schedule guard belum ada");
        }
    }

    // ---- Activity Log (/activity_log.json) ----
    {
        // DynamicJsonDocument karena 50 entri × ~60 byte = ~3KB
        DynamicJsonDocument doc(8192);
        if (readJsonFile(FILE_ACTIVITY_LOG, doc)) {
            _activityLog.head  = doc["head"]  | (uint8_t)0;
            _activityLog.count = doc["count"] | (uint16_t)0;
            // Clamp count ke batas maksimum
            if (_activityLog.count > ACTIVITY_LOG_MAX_ENTRIES)
                _activityLog.count = ACTIVITY_LOG_MAX_ENTRIES;

            JsonArray arr = doc["entries"];
            uint8_t i = 0;
            for (JsonObject obj : arr) {
                if (i >= ACTIVITY_LOG_MAX_ENTRIES) break;
                _activityLog.entries[i].ts  = obj["ts"]  | (uint32_t)0;
                _activityLog.entries[i].src = obj["src"] | "";
                i++;
            }
            Serial.printf("[Storage] activity log dimuat: %u entri\n", _activityLog.count);
        } else {
            Serial.println("[Storage] activity_log.json tidak ada, mulai kosong");
        }
    }

    return true;
}

// -----------------------------------------------------------------------------
// saveSettings() — atomic write ke /settings.json
// -----------------------------------------------------------------------------
bool StorageManager::saveSettings() {
    StaticJsonDocument<512> doc;
    doc["master"]           = _settings.master;
    doc["spray_ms"]         = _settings.sprayMs;
    doc["wifi_timeout_min"] = _settings.wifiTimeoutMin;
    doc["tz_offset"]        = _settings.tzOffset;
    doc["di_enabled"]       = _settings.diEnabled;
    doc["di_interval_min"]  = _settings.diIntervalMin;
    doc["ap_ssid"]          = _settings.apSsid;
    doc["ap_password"]      = _settings.apPassword;
    doc["spray_repeat"]     = _settings.sprayRepeat;
    // ntpSynced tidak di-persist (runtime flag)

    switch (_settings.powerMode) {
        case PowerMode::ACTIVE:   doc["power_mode"] = "active";   break;
        case PowerMode::MAX_SAVE: doc["power_mode"] = "max_save"; break;
        default:                  doc["power_mode"] = "balanced"; break;
    }

    bool ok = writeJsonFile(FILE_SETTINGS, doc);
    if (ok) Serial.println("[Storage] settings.json disimpan");
    return ok;
}

// -----------------------------------------------------------------------------
// saveWifi() / clearWifi() — baca/tulis /wifi.json
// -----------------------------------------------------------------------------
bool StorageManager::saveWifi(const String& ssid, const String& password) {
    StaticJsonDocument<256> doc;
    doc["ssid"]     = ssid;
    doc["password"] = password;
    bool ok = writeJsonFile(FILE_WIFI, doc);
    if (ok) Serial.printf("[Storage] wifi.json disimpan (ssid=%s)\n", ssid.c_str());
    return ok;
}

bool StorageManager::clearWifi() {
    LittleFS.remove(FILE_WIFI);
    Serial.println("[Storage] wifi.json dihapus");
    return true;
}

bool StorageManager::loadWifi(String& ssid, String& password) {
    StaticJsonDocument<256> doc;
    if (!readJsonFile(FILE_WIFI, doc)) return false;
    ssid     = doc["ssid"]     | "";
    password = doc["password"] | "";
    return ssid.length() > 0;
}

// -----------------------------------------------------------------------------
// saveSchedules() — baca/tulis /schedules.json (max 10 entri)
// -----------------------------------------------------------------------------
bool StorageManager::saveSchedules() {
    // DynamicJsonDocument karena ukuran bervariasi
    DynamicJsonDocument doc(4096);
    JsonArray arr = doc.to<JsonArray>();

    // Batasi ke SCHEDULE_MAX_ENTRIES
    size_t limit = min(_schedules.size(), (size_t)SCHEDULE_MAX_ENTRIES);
    for (size_t idx = 0; idx < limit; idx++) {
        const ScheduleEntry& e = _schedules[idx];
        JsonObject obj = arr.createNestedObject();
        obj["id"]           = e.id;
        obj["label"]        = e.label;
        obj["interval_min"] = e.intervalMin;

        JsonArray days = obj.createNestedArray("days");
        for (int d = 0; d < 7; d++) {
            if (e.days[d]) days.add(d);
        }

        char buf[6];
        snprintf(buf, sizeof(buf), "%02d:%02d", e.startHour, e.startMin);
        obj["start"] = buf;
        snprintf(buf, sizeof(buf), "%02d:%02d", e.endHour, e.endMin);
        obj["end"] = buf;

        switch (e.status) {
            case ScheduleStatus::SKIP_ONCE: obj["status"] = "skip_once"; break;
            case ScheduleStatus::SCHED_DISABLED:  obj["status"] = "disabled";  break;
            default:                        obj["status"] = "active";    break;
        }
    }

    bool ok = writeJsonFile(FILE_SCHEDULES, doc);
    if (ok) Serial.printf("[Storage] schedules.json disimpan (%d entri)\n", (int)limit);
    return ok;
}

// -----------------------------------------------------------------------------
// saveRefill() — baca/tulis /refill.json
// -----------------------------------------------------------------------------
bool StorageManager::saveRefill() {
    StaticJsonDocument<128> doc;
    doc["capacity_ml"] = _refill.capacityMl;
    doc["max_sprays"]  = _refill.maxSprays;
    doc["spray_count"] = _refill.sprayCount;
    bool ok = writeJsonFile(FILE_REFILL, doc);
    if (ok) Serial.printf("[Storage] refill.json disimpan (count=%u)\n", _refill.sprayCount);
    return ok;
}

// -----------------------------------------------------------------------------
// appendActivityLog() — circular buffer 50 entri di /activity_log.json
// -----------------------------------------------------------------------------
bool StorageManager::appendActivityLog(uint32_t ts, const String& src) {
    // Tulis ke slot head (circular buffer FIFO)
    _activityLog.entries[_activityLog.head].ts  = ts;
    _activityLog.entries[_activityLog.head].src = src;
    _activityLog.head = (_activityLog.head + 1) % ACTIVITY_LOG_MAX_ENTRIES;
    if (_activityLog.count < ACTIVITY_LOG_MAX_ENTRIES) _activityLog.count++;

    // Simpan ke flash — pre-allocate 50 slot
    DynamicJsonDocument doc(8192);
    doc["head"]  = _activityLog.head;
    doc["count"] = _activityLog.count;

    JsonArray arr = doc.createNestedArray("entries");
    for (uint8_t i = 0; i < ACTIVITY_LOG_MAX_ENTRIES; i++) {
        JsonObject obj = arr.createNestedObject();
        obj["ts"]  = _activityLog.entries[i].ts;
        obj["src"] = _activityLog.entries[i].src;
    }

    return writeJsonFile(FILE_ACTIVITY_LOG, doc);
}

// -----------------------------------------------------------------------------
// clearActivityLog() — hapus semua entri dari RAM dan flash
// -----------------------------------------------------------------------------
bool StorageManager::clearActivityLog() {
    // Reset struct secara manual (tidak pakai memset karena ada String members)
    _activityLog.head  = 0;
    _activityLog.count = 0;
    for (uint8_t i = 0; i < ACTIVITY_LOG_MAX_ENTRIES; i++) {
        _activityLog.entries[i].ts  = 0;
        _activityLog.entries[i].src = "";
    }
    LittleFS.remove(FILE_ACTIVITY_LOG);
    Serial.println("[Storage] activity log dihapus");
    return true;
}

// =============================================================================
// Password Hashing — SHA-256 via mbedtls (built-in ESP32 SDK)
// =============================================================================

String StorageManager::hashPassword(const String& password) {
    uint8_t hash[32];

    // Gunakan mbedtls_md API (kompatibel dengan semua versi ESP32 SDK)
    const mbedtls_md_info_t* mdInfo = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    mbedtls_md_context_t ctx;
    mbedtls_md_init(&ctx);
    mbedtls_md_setup(&ctx, mdInfo, 0);  // 0 = tidak pakai HMAC
    mbedtls_md_starts(&ctx);
    mbedtls_md_update(&ctx,
                      (const uint8_t*)password.c_str(),
                      password.length());
    mbedtls_md_finish(&ctx, hash);
    mbedtls_md_free(&ctx);

    // Konversi ke hex string 64 karakter
    String result;
    result.reserve(64);
    for (int i = 0; i < 32; i++) {
        char buf[3];
        snprintf(buf, sizeof(buf), "%02x", hash[i]);
        result += buf;
    }
    return result;
}

bool StorageManager::verifyPassword(const String& password, const String& hash) {
    return hashPassword(password) == hash;
}

bool StorageManager::saveLastScheduledSlot(int64_t slot) {
    if (slot < 0) return false;
    StaticJsonDocument<128> doc;
    doc["slot"] = slot;
    doc["version"] = 1;
    bool ok = writeJsonFile(FILE_SCHEDULE_GUARD, doc);
    if (ok) Serial.printf("[Storage] Schedule guard disimpan: slot %lld\n", (long long)slot);
    else    Serial.printf("[Storage] GAGAL simpan schedule guard: slot %lld\n", (long long)slot);
    return ok;
}

int64_t StorageManager::loadLastScheduledSlot() {
    StaticJsonDocument<128> doc;
    if (!readJsonFile(FILE_SCHEDULE_GUARD, doc)) return -1;
    long long slot = doc["slot"] | (long long)-1;
    return (int64_t)slot;
}

bool StorageManager::savePasswordHash(const String& hash) {
    StaticJsonDocument<128> doc;
    doc["hash"] = hash;
    return writeJsonFile("/auth.json", doc);
}

String StorageManager::loadPasswordHash() {
    StaticJsonDocument<128> doc;
    if (!readJsonFile("/auth.json", doc)) {
        // Pertama kali: hash password default dari config.h dan simpan
        String defaultHash = hashPassword(String(WEBAPP_PASSWORD));
        savePasswordHash(defaultHash);
        Serial.println("[Storage] auth.json dibuat dengan hash password default");
        return defaultHash;
    }
    return doc["hash"] | "";
}

// =============================================================================
// Accessor
// =============================================================================

Settings& StorageManager::getSettings() {
    return _settings;
}

std::vector<ScheduleEntry>& StorageManager::getSchedules() {
    return _schedules;
}

RefillData& StorageManager::getRefill() {
    return _refill;
}

ActivityLog& StorageManager::getActivityLog() {
    return _activityLog;
}

// =============================================================================
// Private — Atomic Write Pattern
// =============================================================================

/**
 * writeJsonFile() — tulis JSON ke file secara atomic.
 * Pola: tulis ke path+".tmp" → rename ke path.
 * Mencegah korupsi data saat power loss di tengah penulisan.
 */
bool StorageManager::writeJsonFile(const char* path, const JsonDocument& doc) {
    String tmpPath = String(path) + FILE_TMP_SUFFIX;

    // Tulis ke file .tmp
    esp_task_wdt_reset();
    File f = LittleFS.open(tmpPath.c_str(), "w");
    if (!f) {
        Serial.printf("[Storage] Gagal buka %s untuk tulis\n", tmpPath.c_str());
        esp_task_wdt_reset();
        return false;
    }

    esp_task_wdt_reset();
    size_t written = serializeJson(doc, f);
    esp_task_wdt_reset();
    f.close();
    esp_task_wdt_reset();

    if (written == 0) {
        Serial.printf("[Storage] Gagal serialisasi JSON ke %s\n", tmpPath.c_str());
        LittleFS.remove(tmpPath.c_str());
        return false;
    }

    // Hapus file target lama (LittleFS tidak mendukung overwrite via rename)
    esp_task_wdt_reset();
    if (LittleFS.exists(path)) {
        LittleFS.remove(path);
    }
    esp_task_wdt_reset();

    // Rename .tmp → target (operasi atomic di LittleFS)
    if (!LittleFS.rename(tmpPath.c_str(), path)) {
        Serial.printf("[Storage] Gagal rename %s → %s\n", tmpPath.c_str(), path);
        // Coba hapus .tmp agar tidak meninggalkan file sisa
        LittleFS.remove(tmpPath.c_str());
        esp_task_wdt_reset();
        return false;
    }

    esp_task_wdt_reset();
    return true;
}

/**
 * readJsonFile() — baca dan parse JSON dari file.
 * Kembalikan false jika file tidak ada, tidak bisa dibuka, atau JSON corrupt.
 */
bool StorageManager::readJsonFile(const char* path, JsonDocument& doc) {
    if (!LittleFS.exists(path)) return false;

    File f = LittleFS.open(path, "r");
    if (!f) {
        Serial.printf("[Storage] Gagal buka %s untuk baca\n", path);
        return false;
    }

    DeserializationError err = deserializeJson(doc, f);
    f.close();

    if (err) {
        Serial.printf("[Storage] JSON parse error di %s: %s\n", path, err.c_str());
        return false;
    }
    return true;
}
