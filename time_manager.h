#pragma once

#include <Arduino.h>
#include <time.h>
#include "config.h"

// =============================================================================
// TimeManager — Sinkronisasi Waktu (NTP + Client_Time_Sync + Flash persistence)
// =============================================================================
// Karena tidak ada modul RTC, waktu dijaga dengan cara:
//   1. Saat boot: muat unix timestamp terakhir dari flash → set ke sistem
//   2. Saat WiFi tersedia: sync NTP (paling akurat)
//   3. Saat user buka web: sync dari jam browser (fallback)
//   4. Setiap SAVE_INTERVAL_MS: simpan unix timestamp ke flash
// Dengan ini jam tetap berjalan meski restart / brownout.
// =============================================================================

class TimeManager {
public:
    // Inisialisasi — muat waktu dari flash, lalu coba NTP jika WiFi tersedia
    static void init();

    // Update periodik (dipanggil dari loop setiap detik):
    //   - Simpan unix timestamp ke flash setiap TIME_SAVE_INTERVAL_MS
    //   - Re-sync NTP setiap NTP_SYNC_INTERVAL_MS
    static void update(uint32_t now);

    // Sinkronisasi dari NTP (blocking, max NTP_MAX_RETRIES percobaan)
    static bool syncFromNTP();

    // Sinkronisasi dari klien browser.
    // Selalu update sistem kecuali NTP baru saja sync (< 1 menit).
    // Jika tzOffset berubah, persist ke settings.
    static void syncFromClient(uint32_t unixTs, int8_t tzOffset);

    // Simpan unix timestamp saat ini ke flash (/time_last.json)
    static void saveTime();

    // Muat unix timestamp dari flash dan set ke sistem (dipanggil saat init)
    static bool loadTime();

    // Ambil waktu lokal saat ini
    static struct tm getLocalTime();

    // Ambil Unix timestamp saat ini
    static uint32_t getUnixTime();

    // Status sinkronisasi
    static bool isNTPSynced();
    static bool isTimeSynced();  // NTP atau Client_Time_Sync; flash bukan sinkronisasi

private:
    static bool     _ntpSynced;
    static bool     _clientSynced;
    static bool     _flashLoaded;       // waktu dimuat dari flash saat boot
    static uint32_t _lastNTPSyncMs;
    static uint32_t _lastTimeSaveMs;    // kapan terakhir simpan ke flash
    static uint8_t  _ntpFailCount;
};
