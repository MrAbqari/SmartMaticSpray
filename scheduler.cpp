#include "scheduler.h"
#include "spray.h"
#include "time_manager.h"
#include "wifi_manager.h"
#include "web_server.h"
#include "power.h"

// =============================================================================
// Static member definitions
// =============================================================================
uint32_t ScheduleManager::_lastEvalMs          = 0;
int      ScheduleManager::_lastDay             = -1;
uint32_t ScheduleManager::_lastDefaultSprayMs  = 0;
uint8_t  ScheduleManager::_repeatRemaining     = 0;
uint32_t ScheduleManager::_repeatNextMs        = 0;
String   ScheduleManager::_repeatSrc           = "";
uint8_t  ScheduleManager::_cycleSprayCount     = 0;
bool     ScheduleManager::_cycleArmed           = false;
int64_t  ScheduleManager::_lastScheduledSlot    = -1;

// =============================================================================
// Public Methods
// =============================================================================

// =============================================================================
// HARD SPRAY GATE
// =============================================================================
// TIDAK ADA jalur spray otomatis yang boleh melewati fungsi ini.
// Syarat WAJIB:
//   1) WiFi connected
//   2) NTP synced
//   3) Web Server ready/listening
// Koneksi WiFi khusus scheduler TIDAK langsung membuka hotspot setelah 1 sesi
// gagal; retry sesi berikutnya ditangani pada kesempatan jadwal berikutnya.
bool ScheduleManager::ensureSprayPrerequisitesBlocking() {
    // Provisioning/Hotspot bukan koneksi STA yang memenuhi syarat spray.
    if (WiFiManager::getState() == WiFiState::PROVISIONING) {
        Serial.println("[Scheduler] Provisioning/Hotspot aktif — SPRAY DITAHAN");
        return false;
    }

    // Wajib WiFi connected.
    if (!WiFiManager::isConnected()) {
        if (!PowerManager::ensureWifiForSchedule()) {
            Serial.println("[Scheduler] WiFi belum connected — SPRAY DITAHAN");
            return false;
        }
    }

    // Tegaskan lagi setelah fungsi koneksi kembali.
    if (!WiFiManager::isConnected()) {
        Serial.println("[Scheduler] WiFi masih belum connected — SPRAY DITAHAN");
        return false;
    }

    // Wajib NTP, bukan sekadar waktu dari flash/client lama.
    if (!TimeManager::isNTPSynced()) {
        Serial.println("[Scheduler] NTP belum synced — melakukan NTP sync blocking...");
        if (!TimeManager::syncFromNTP()) {
            Serial.println("[Scheduler] NTP sync gagal — SPRAY DITAHAN");
            return false;
        }
    }

    // Preparation gate: pastikan STA, IP, mDNS, dan HTTP listener sudah READY.
    // Tidak ada self-HTTP health probe. FINAL check tetap dilakukan oleh
    // SprayController::spray() tepat sebelum MOSFET ON.
    if (!WebServer::ensureNetworkReady()) {
        Serial.println("[Scheduler] Web HARD READY belum tercapai — SPRAY DITAHAN");
        return false;
    }

    if (!WiFiManager::isConnected() ||
        !TimeManager::isNTPSynced() ||
        !WiFiManager::isMDNSReady() ||
        !WebServer::isReady()) {
        Serial.println("[Scheduler] Preparation gate gagal — WiFi + NTP + mDNS + Web belum READY");
        return false;
    }

    Serial.println("[Scheduler] Preparation gate LULUS: WiFi + NTP + mDNS + HTTP READY");
    return true;
}

void ScheduleManager::evaluate(uint32_t now) {
    // Evaluasi minimal setiap 1 detik. Karena beberapa operasi di dalam scheduler
    // memang BLOCKING (WiFi/NTP), timestamp dievaluasi ulang setelah kembali.
    if (now - _lastEvalMs < 1000) return;
    _lastEvalMs = now;

    // Pulihkan persistent guard terlebih dahulu. Guard ditulis SEBELUM motor ON
    // sehingga reset/power-drop setelah pulse tidak mengulang slot yang sama.
    // Activity log tetap menjadi fallback untuk firmware lama.
    if (_lastScheduledSlot < 0) {
        _lastScheduledSlot = StorageManager::loadLastScheduledSlot();
        if (_lastScheduledSlot >= 0) {
            Serial.printf("[Scheduler] Slot jadwal terakhir dari persistent guard: %lld\n",
                          (long long)_lastScheduledSlot);
        }
    }

    if (_lastScheduledSlot < 0) {
        ActivityLog& log = StorageManager::getActivityLog();
        if (log.count > 0) {
            uint8_t lastIndex = (log.head == 0) ? (ACTIVITY_LOG_MAX_ENTRIES - 1) : (log.head - 1);
            const ActivityEntry& last = log.entries[lastIndex];
            if (last.ts >= 1577836800UL && last.src.startsWith("schedule:")) {
                for (const auto& e : StorageManager::getSchedules()) {
                    time_t recoveredDue = 0;
                    if (getLatestDueSlot(e, (time_t)last.ts, recoveredDue)) {
                        _lastScheduledSlot = (int64_t)recoveredDue / 60LL;
                        break;
                    }
                }
                if (_lastScheduledSlot < 0) {
                    _lastScheduledSlot = (int64_t)last.ts / 60LL;
                }
                Serial.printf("[Scheduler] Slot jadwal terakhir dari log dipulihkan: %lld\n",
                              (long long)_lastScheduledSlot);
            }
        }
    }

    if (!StorageManager::getSettings().master) return;

    // -------------------------------------------------------------------------
    // REPEAT CYCLE
    // -------------------------------------------------------------------------
    // Repeat adalah bagian dari SATU siklus yang sudah lolos hard gate pada
    // spray pertama. Tidak ada scheduler slot baru yang boleh diproses selama
    // repeat masih pending. Setiap repeat tetap wajib melewati final gate.
    if (_repeatRemaining > 0) {
        // Repeat TIDAK PERNAH boleh berdiri sendiri. Ia hanya sah bila spray #1
        // pada siklus yang sama sudah benar-benar berhasil melewati hard gate.
        if (!_cycleArmed) {
            Serial.println("[Scheduler] Repeat state tidak armed — dibatalkan tanpa spray");
            _repeatRemaining = 0;
            _repeatNextMs = 0;
            _repeatSrc = "";
            _cycleSprayCount = 0;
            return;
        }

        if ((int32_t)(millis() - _repeatNextMs) >= 0) {
            if (!ensureSprayPrerequisitesBlocking()) {
                _lastEvalMs = millis();
                Serial.println("[Scheduler] Repeat ditahan — WiFi + NTP + mDNS + HTTP Web belum READY");
                return;
            }

            _lastEvalMs = millis();

            if (SprayController::isSpraying()) {
                // Tunggu motor benar-benar selesai; jangan memanggil spray() lagi.
                _repeatNextMs = millis() + 1000UL;
                return;
            }

            // Hard safety stop: tidak ada 1 siklus pun yang boleh menghasilkan
            // lebih dari SPRAY_REPEAT_MAX spray, walaupun state repeat korup.
            if (_cycleSprayCount >= SPRAY_REPEAT_MAX) {
                _repeatRemaining = 0;
                _repeatSrc = "";
                _repeatNextMs = 0;
                _cycleSprayCount = 0;
                _cycleArmed = false;
                Serial.println("[Scheduler] HARD LIMIT spray tercapai — siklus diakhiri");
                return;
            }

            if (SprayController::spray(_repeatSrc)) {
                ++_cycleSprayCount;
                --_repeatRemaining;
                if (_repeatRemaining > 0) {
                    // PENTING: gunakan millis() SETELAH blocking gate selesai,
                    // bukan 'now' yang diambil sebelum koneksi/NTP.
                    _repeatNextMs = millis() + SPRAY_REPEAT_DELAY_MS;
                    Serial.printf("[Scheduler] Repeat berhasil — sisa %u spray, jeda %lu detik\n",
                                  _repeatRemaining, SPRAY_REPEAT_DELAY_MS / 1000UL);
                } else {
                    _repeatSrc = "";
                    _repeatNextMs = 0;
                    _cycleSprayCount = 0;
                    _cycleArmed = false;
                    Serial.println("[Scheduler] Semua repeat selesai — siklus benar-benar berakhir");
                }
            } else {
                // Busy/penolakan = jangan mengulang spray. Coba lagi setelah motor
                // benar-benar idle, dengan jeda kecil yang terkontrol.
                _repeatNextMs = millis() + 1000UL;
                Serial.println("[Scheduler] Repeat ditolak/busy — tidak menambah jumlah spray");
            }
        }
        return;
    }

    struct tm t = TimeManager::getLocalTime();
    if (t.tm_year + 1900 < 2020) return;

    checkDayRollover(t);

    // -------------------------------------------------------------------------
    // CARI SATU SLOT JADWAL TERBARU YANG DUE
    // -------------------------------------------------------------------------
    // Penting: cari slot dulu. Setelah ketemu, baru lakukan hard gate SEKALI.
    // Tidak ada lagi pola "prepare -> gagal -> loop ulang -> spray".
    auto& schedules = StorageManager::getSchedules();
    const time_t nowTs = (time_t)TimeManager::getUnixTime();

    bool foundDue = false;
    bool anyScheduleActive = false;
    time_t bestDueTs = 0;
    size_t bestIndex = 0;

    for (size_t i = 0; i < schedules.size(); ++i) {
        ScheduleEntry& e = schedules[i];
        if (e.status == ScheduleStatus::SCHED_DISABLED) continue;
        if (e.status == ScheduleStatus::SKIP_ONCE) continue;

        if (isDayMatch(e, t.tm_wday) && isInActiveWindow(e, t)) {
            anyScheduleActive = true;
        }

        time_t dueTs = 0;
        if (!getLatestDueSlot(e, nowTs, dueTs)) continue;

        const int64_t dueSlot = (int64_t)dueTs / 60LL;
        if (dueSlot == _lastScheduledSlot) continue;

        if (!foundDue || dueTs > bestDueTs) {
            foundDue = true;
            bestDueTs = dueTs;
            bestIndex = i;
        }
    }

    // -------------------------------------------------------------------------
    // SLOT DUE → HARD GATE → KUNCI SLOT → 1 KALI SPRAY PERTAMA
    // -------------------------------------------------------------------------
    if (foundDue) {
        ScheduleEntry& e = schedules[bestIndex];
        int64_t dueSlot = (int64_t)bestDueTs / 60LL;

        if (!ensureSprayPrerequisitesBlocking()) {
            _lastEvalMs = millis();
            Serial.printf("[Scheduler] Slot %lld belum memenuhi prasyarat — 0 spray\n",
                          (long long)dueSlot);
            return;
        }

        // Gate WiFi/NTP dapat memakan waktu puluhan detik sampai beberapa menit.
        // Karena grace period harus BENAR-BENAR dihormati, hitung ulang slot
        // setelah gate selesai. Jangan mengeksekusi slot yang sudah kedaluwarsa
        // hanya karena proses koneksi dimulai sebelum grace habis.
        time_t verifiedDueTs = 0;
        const time_t verifiedNowTs = (time_t)TimeManager::getUnixTime();
        if (!getLatestDueSlot(e, verifiedNowTs, verifiedDueTs)) {
            _lastEvalMs = millis();
            Serial.printf("[Scheduler] Slot %lld kedaluwarsa saat proses READY — 0 spray\n",
                          (long long)dueSlot);
            return;
        }

        dueSlot = (int64_t)verifiedDueTs / 60LL;
        if (dueSlot == _lastScheduledSlot) {
            _lastEvalMs = millis();
            return;
        }

        String src = "schedule:";
        src += (e.label.length() > 0) ? e.label : generateDefaultLabel(e);

        // KUNCI SLOT SECARA PERSISTEN SEBELUM MOTOR ON. Jika rail 3.3V drop/noise
        // membuat ESP32 reset tepat setelah MOSFET ON, boot berikutnya tetap tahu
        // bahwa slot ini sudah dikonsumsi. Jika guard gagal ditulis, spray ditahan.
        if (!StorageManager::saveLastScheduledSlot(dueSlot)) {
            _lastEvalMs = millis();
            Serial.printf("[Scheduler] SLOT %lld gagal dikunci ke flash — SPRAY DITAHAN\n",
                          (long long)dueSlot);
            return;
        }

        _lastScheduledSlot = dueSlot;
        Serial.printf("[Scheduler] SLOT %lld TERKUNCI sebelum motor ON\n",
                      (long long)dueSlot);

        // FINAL HARD WEB CHECK tetap dilakukan DI DALAM SprayController::spray(),
        // tepat sebelum MOSFET ON. Jika final gate gagal, tidak ada pulse motor.
        if (!SprayController::spray(src)) {
            _lastEvalMs = millis();
            Serial.println("[Scheduler] Spray pertama ditolak FINAL HARD GATE setelah slot terkunci — 0 pulse");
            return;
        }

        // Slot sudah dikunci sebelum pulse; sekarang tandai runtime cycle.
        struct tm sprayTime = TimeManager::getLocalTime();
        e.lastSprayMin = sprayTime.tm_hour * 60 + sprayTime.tm_min;

        // Mulai penghitung satu siklus. Inilah spray #1; repeat hanya boleh
        // melanjutkan sampai total SPRAY_REPEAT_MAX (maks 5).
        _cycleSprayCount = 1;
        _cycleArmed = true;

        const Settings& cfg = StorageManager::getSettings();
        uint8_t repeat = constrain(cfg.sprayRepeat,
                                   (uint8_t)1,
                                   (uint8_t)SPRAY_REPEAT_MAX);
        Serial.printf("[Scheduler] Setting sprayRepeat aktif = %u\n", repeat);

        if (repeat > 1) {
            _repeatRemaining = repeat - 1;  // Maksimum 4 repeat tambahan → total maksimum 5 spray.
            _repeatSrc       = src;
            // PENTING: mulai jeda dari WAKTU SPRAY SESUNGGUHNYA, bukan timestamp
            // 'now' sebelum proses WiFi/NTP.
            _repeatNextMs    = millis() + SPRAY_REPEAT_DELAY_MS;
            Serial.printf("[Scheduler] Siklus dimulai: total %u spray, masih %u, jeda %lu detik\n",
                          repeat,
                          _repeatRemaining,
                          SPRAY_REPEAT_DELAY_MS / 1000UL);
        } else {
            // sprayRepeat=1 berarti tepat satu pulse. Bersihkan state repeat lama.
            _repeatRemaining = 0;
            _repeatSrc = "";
            _repeatNextMs = 0;
            _cycleSprayCount = 0;
            _cycleArmed = false;
            Serial.printf("[Scheduler] Slot %lld selesai — tepat 1 spray, repeat=0\n",
                          (long long)dueSlot);
        }

        _lastEvalMs = millis();
        return;
    }

    // -------------------------------------------------------------------------
    // BELUM ADA SLOT DUE → PREPARE MAKSIMUM 3 MENIT SEBELUM SLOT BERIKUTNYA
    // -------------------------------------------------------------------------
    const uint32_t untilNext = msUntilNextSpray();
    if (untilNext <= SCHEDULE_PREPARE_BEFORE_MS) {
        bool ready = ensureSprayPrerequisitesBlocking();
        _lastEvalMs = millis();
        if (ready) {
            Serial.printf("[Scheduler] Persiapan selesai: WiFi + NTP + mDNS + HTTP Web READY, slot berikutnya dalam %lu detik\n",
                          untilNext / 1000UL);
        } else {
            Serial.println("[Scheduler] Persiapan belum berhasil — belum ada spray karena slot belum due");
        }
        return;
    }

    // -------------------------------------------------------------------------
    // DEFAULT INTERVAL
    // -------------------------------------------------------------------------
    // Fungsi ini juga memiliki HARD GATE sendiri sebelum spray.
    if (!anyScheduleActive) {
        evaluateDefaultInterval(now);
        _lastEvalMs = millis();
    }
}

void ScheduleManager::triggerRepeat(const String& src, uint8_t remaining) {
    if (remaining == 0) return;
    // Jangan overwrite siklus yang sedang berjalan.
    if (_repeatRemaining > 0) {
        Serial.println("[Scheduler] Repeat ditolak — masih ada siklus repeat yang berjalan");
        return;
    }
    _repeatRemaining = constrain(remaining, (uint8_t)0, (uint8_t)(SPRAY_REPEAT_MAX - 1));
    _repeatNextMs    = millis() + SPRAY_REPEAT_DELAY_MS;
    _repeatSrc       = src;
    _cycleSprayCount = 1;  // Spray manual pertama sudah dilakukan oleh WebServer.
    _cycleArmed      = true;
    Serial.printf("[Scheduler] Repeat manual: %d kali lagi, jeda %lu detik\n",
                  _repeatRemaining, SPRAY_REPEAT_DELAY_MS / 1000);
}

bool ScheduleManager::isAnyScheduleActive() {
    if (!TimeManager::isTimeSynced()) return false;
    struct tm t = TimeManager::getLocalTime();

    for (const auto& e : StorageManager::getSchedules()) {
        if (e.status != ScheduleStatus::ACTIVE) continue;
        if (!isDayMatch(e, t.tm_wday)) continue;
        if (isInActiveWindow(e, t)) return true;
    }
    return false;
}

const ScheduleEntry* ScheduleManager::getActiveSchedule() {
    if (!TimeManager::isTimeSynced()) return nullptr;
    struct tm t = TimeManager::getLocalTime();

    for (const auto& e : StorageManager::getSchedules()) {
        if (e.status != ScheduleStatus::ACTIVE) continue;
        if (!isDayMatch(e, t.tm_wday)) continue;
        if (isInActiveWindow(e, t)) return &e;
    }
    return nullptr;
}

String ScheduleManager::generateId() {
    // UUID v4 sederhana menggunakan esp_random()
    char buf[37];
    uint32_t r[4];
    for (int i = 0; i < 4; i++) r[i] = esp_random();

    // Set version (4) dan variant bits
    r[1] = (r[1] & 0xFFFF0FFF) | 0x00004000;  // version 4
    r[2] = (r[2] & 0x3FFFFFFF) | 0x80000000;  // variant 10xx

    snprintf(buf, sizeof(buf),
             "%08x-%04x-%04x-%04x-%04x%08x",
             r[0],
             (r[1] >> 16) & 0xFFFF,
             r[1] & 0xFFFF,
             (r[2] >> 16) & 0xFFFF,
             r[2] & 0xFFFF,
             r[3]);
    return String(buf);
}

String ScheduleManager::generateDefaultLabel(const ScheduleEntry& e) {
    // Format: "Sen-Jum 07:00–23:00"
    const char* dayNames[] = {"Min", "Sen", "Sel", "Rab", "Kam", "Jum", "Sab"};

    String days = "";
    int firstDay = -1, lastDay = -1;
    for (int d = 0; d < 7; d++) {
        if (e.days[d]) {
            if (firstDay < 0) firstDay = d;
            lastDay = d;
        }
    }

    if (firstDay == lastDay) {
        days = dayNames[firstDay];
    } else {
        days = String(dayNames[firstDay]) + "-" + dayNames[lastDay];
    }

    char buf[32];
    snprintf(buf, sizeof(buf), "%s %02d:%02d–%02d:%02d",
             days.c_str(), e.startHour, e.startMin, e.endHour, e.endMin);
    return String(buf);
}

// =============================================================================
// Private Methods
// =============================================================================

bool ScheduleManager::isInActiveWindow(const ScheduleEntry& e, const struct tm& t) {
    int nowMin   = t.tm_hour * 60 + t.tm_min;
    int startMin = e.startHour * 60 + e.startMin;
    int endMin   = e.endHour   * 60 + e.endMin;

    if (startMin <= endMin) {
        // Window normal (tidak melewati tengah malam)
        return nowMin >= startMin && nowMin <= endMin;
    } else {
        // Window melewati tengah malam (misal 22:00–06:00)
        return nowMin >= startMin || nowMin <= endMin;
    }
}

bool ScheduleManager::isDayMatch(const ScheduleEntry& e, int wday) {
    // wday: 0=Minggu, 1=Senin, ..., 6=Sabtu
    return e.days[wday] == 1;
}

bool ScheduleManager::shouldSprayNow(const ScheduleEntry& e, const struct tm& t) {
    (void)t;
    time_t dueTs = 0;
    return getLatestDueSlot(e, (time_t)TimeManager::getUnixTime(), dueTs);
}

bool ScheduleManager::getLatestDueSlot(const ScheduleEntry& e, time_t nowTs, time_t& dueTs) {
    if (e.status == ScheduleStatus::SCHED_DISABLED ||
        e.status == ScheduleStatus::SKIP_ONCE ||
        e.intervalMin == 0) {
        return false;
    }

    if (nowTs < 1577836800) return false;

    struct tm nowLocal = {};
    localtime_r(&nowTs, &nowLocal);

    time_t todayMidnight = nowTs -
        (time_t)(nowLocal.tm_hour * 3600L + nowLocal.tm_min * 60L + nowLocal.tm_sec);

    bool found = false;
    time_t bestDue = 0;

    // Cek hari ini dan kemarin. Kemarin diperlukan untuk Active_Window yang
    // melewati tengah malam serta untuk grace period setelah pergantian hari.
    for (int dayOffset = -1; dayOffset <= 0; ++dayOffset) {
        time_t baseDayTs = todayMidnight + (time_t)dayOffset * 86400L;
        struct tm baseDay = {};
        localtime_r(&baseDayTs, &baseDay);

        if (!isDayMatch(e, baseDay.tm_wday)) continue;

        const int startMin = e.startHour * 60 + e.startMin;
        const int endMin   = e.endHour * 60 + e.endMin;

        int windowDuration = 0;
        if (startMin < endMin) {
            windowDuration = endMin - startMin;
        } else if (startMin > endMin) {
            windowDuration = (endMin + 1440) - startMin;
        } else {
            // start == end dianggap window kosong, mengikuti perilaku lama.
            continue;
        }

        // Cari slot interval terakhir pada window yang sudah terjadi.
        for (int elapsed = 0; elapsed <= windowDuration; elapsed += e.intervalMin) {
            int candidateMin = startMin + elapsed;
            time_t candidateTs = baseDayTs + (time_t)candidateMin * 60L;

            if (candidateTs > nowTs) break;
            if (!found || candidateTs > bestDue) {
                bestDue = candidateTs;
                found = true;
            }
        }
    }

    if (!found) return false;

    // Slot masih boleh dikejar maksimal 5 menit setelah waktunya.
    const int64_t ageMs = ((int64_t)nowTs - (int64_t)bestDue) * 1000LL;
    if (ageMs < 0 || ageMs > (int64_t)SCHEDULE_GRACE_PERIOD_MS) return false;

    dueTs = bestDue;
    return true;
}

uint32_t ScheduleManager::msUntilNextSpray() {
    // Waktu dari flash boleh dipakai HANYA untuk menghitung kapan harus wake/prep.
    // Spray tetap dikunci oleh ensureSchedulePrerequisitesBlocking(), yang wajib
    // mendapatkan WiFi + NTP + mDNS + HTTP Web READY terlebih dahulu.
    const time_t nowTs = (time_t)TimeManager::getUnixTime();
    if (nowTs < 1577836800) return UINT32_MAX;

    struct tm nowLocal = TimeManager::getLocalTime();
    time_t todayMidnight = nowTs;
    todayMidnight -= (nowLocal.tm_hour * 3600L + nowLocal.tm_min * 60L + nowLocal.tm_sec);

    uint32_t best = UINT32_MAX;
    auto& schedules = StorageManager::getSchedules();

    // Cek kemarin juga karena Active_Window dapat melewati tengah malam.
    for (int dayOffset = -1; dayOffset <= 7; dayOffset++) {
        time_t baseDayTs = todayMidnight + (time_t)dayOffset * 86400L;
        struct tm baseDay = {};
        localtime_r(&baseDayTs, &baseDay);

        for (const auto& e : schedules) {
            if (e.status != ScheduleStatus::ACTIVE) continue;
            if (!isDayMatch(e, baseDay.tm_wday)) continue;

            const int startMin = e.startHour * 60 + e.startMin;
            const int endMin   = e.endHour   * 60 + e.endMin;

            // Sama seperti isInActiveWindow(): start == end berarti window kosong.
            int windowDuration = 0;
            if (startMin < endMin) {
                windowDuration = endMin - startMin;
            } else if (startMin > endMin) {
                windowDuration = (endMin + 1440) - startMin;
            } else {
                continue;
            }

            if (e.intervalMin == 0) continue;

            // Cari semua slot interval yang masih berada di Active_Window.
            for (int elapsed = 0; elapsed <= windowDuration; elapsed += e.intervalMin) {
                int candidateMin = startMin + elapsed;
                time_t candidateTs = baseDayTs + (time_t)candidateMin * 60L;

                if (candidateTs < nowTs) continue;

                uint64_t diff = (uint64_t)(candidateTs - nowTs) * 1000ULL;
                if (diff < best) {
                    best = (diff > UINT32_MAX) ? UINT32_MAX : (uint32_t)diff;
                }
            }
        }
    }

    return best;
}

void ScheduleManager::checkDayRollover(const struct tm& t) {
    if (_lastDay == t.tm_mday) return;
    if (_lastDay == -1) {
        _lastDay = t.tm_mday;
        return;
    }

    // Hari berganti — reset semua skip_once → active
    _lastDay = t.tm_mday;
    bool changed = false;

    for (auto& e : StorageManager::getSchedules()) {
        if (e.status == ScheduleStatus::SKIP_ONCE) {
            e.status = ScheduleStatus::ACTIVE;
            changed = true;
        }
    }

    if (changed) {
        StorageManager::saveSchedules();
        Serial.println("[Scheduler] Hari berganti: skip_once → active");
    }
}

void ScheduleManager::evaluateDefaultInterval(uint32_t now) {
    const Settings& s = StorageManager::getSettings();
    if (!s.diEnabled) return;

    uint32_t intervalMs = (uint32_t)s.diIntervalMin * 60000UL;

    // Inisialisasi _lastDefaultSprayMs saat pertama kali masuk window
    // agar tidak langsung spray saat boot — tunggu interval penuh
    if (_lastDefaultSprayMs == 0) {
        _lastDefaultSprayMs = now;
        return;
    }

    if (now - _lastDefaultSprayMs >= intervalMs) {
        // Default interval juga wajib memenuhi syarat spray yang sama.
        if (!ensureSprayPrerequisitesBlocking()) {
            Serial.println("[Scheduler] Default interval ditahan — WiFi + NTP + mDNS + HTTP Web belum READY");
            return;
        }

        if (SprayController::spray("default_interval")) {
            _lastDefaultSprayMs = millis();
            _cycleSprayCount = 1;
            _cycleArmed = true;
            uint8_t repeat = constrain(StorageManager::getSettings().sprayRepeat,
                                       (uint8_t)1, (uint8_t)SPRAY_REPEAT_MAX);
            if (repeat > 1) {
                _repeatRemaining = repeat - 1;
                _repeatSrc = "default_interval";
                _repeatNextMs = millis() + SPRAY_REPEAT_DELAY_MS;
                Serial.printf("[Scheduler] Default interval: total %u spray, repeat dijadwalkan\n", repeat);
            } else {
                _repeatRemaining = 0;
                _repeatSrc = "";
                _repeatNextMs = 0;
                _cycleSprayCount = 0;
                _cycleArmed = false;
            }
        }
    }
}
