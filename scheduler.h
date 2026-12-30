#pragma once

#include <Arduino.h>
#include <time.h>
#include "config.h"
#include "storage.h"

// =============================================================================
// ScheduleManager — Evaluasi Jadwal & Default Interval
// =============================================================================

class ScheduleManager {
public:
    // Evaluasi semua jadwal (dipanggil setiap 1 detik dari loop)
    static void evaluate(uint32_t now);

    // Gate WAJIB sebelum spray: WiFi connected + NTP synced + Web ready.
    // Blocking hanya untuk persiapan koneksi/NTP; jika gagal, tidak ada spray.
    static bool ensureSprayPrerequisitesBlocking();

    // Trigger repeat spray dari luar (misal manual spray dari web)
    static void triggerRepeat(const String& src, uint8_t remaining);

    // Apakah masih ada repeat spray yang pending
    static bool isRepeatPending() { return _repeatRemaining > 0; }

    // Hitung waktu tepat menuju slot spray jadwal berikutnya.
    // Digunakan Max Save untuk memulai persiapan WiFi beberapa menit sebelumnya
    // agar koneksi siap paling lambat sekitar 1 menit sebelum jadwal.
    // UINT32_MAX berarti tidak ada slot jadwal yang ditemukan.
    static uint32_t msUntilNextSpray();

    // Apakah ada schedule yang sedang dalam Active_Window
    static bool isAnyScheduleActive();

    // Ambil pointer ke schedule yang sedang aktif (nullptr jika tidak ada)
    static const ScheduleEntry* getActiveSchedule();

    // Generate UUID v4 sederhana menggunakan esp_random()
    static String generateId();

    // Generate label default dari parameter jadwal
    static String generateDefaultLabel(const ScheduleEntry& e);

private:
    // Cek apakah waktu saat ini berada dalam Active_Window entry
    static bool isInActiveWindow(const ScheduleEntry& e, const struct tm& t);

    // Cek apakah hari ini cocok dengan hari aktif entry
    static bool isDayMatch(const ScheduleEntry& e, int wday);

    // Hitung apakah ada slot jadwal yang jatuh sekarang atau masih dalam grace period.
    static bool shouldSprayNow(const ScheduleEntry& e, const struct tm& t);

    // Ambil slot jadwal terakhir (Unix timestamp, dibulatkan ke menit) yang
    // masih boleh dikompensasi pada waktu sekarang.
    static bool getLatestDueSlot(const ScheduleEntry& e, time_t nowTs, time_t& dueTs);

    // Reset semua skip_once → active saat hari berganti
    static void checkDayRollover(const struct tm& t);

    // Evaluasi Default_Interval sebagai fallback
    static void evaluateDefaultInterval(uint32_t now);

    static uint32_t _lastEvalMs;
    static int      _lastDay;
    static uint32_t _lastDefaultSprayMs;
    // State untuk repeat spray
    static uint8_t  _repeatRemaining;   // Sisa jumlah spray yang perlu dilakukan
    static uint32_t _repeatNextMs;      // millis() kapan spray repeat berikutnya
    static String   _repeatSrc;         // Source label untuk repeat spray
    static uint8_t  _cycleSprayCount;   // Hard safety counter: total spray dalam 1 siklus (maks 5)
    static bool     _cycleArmed;        // true hanya setelah spray #1 benar-benar berhasil

    // Slot jadwal terakhir yang sudah berhasil dimulai (Unix minute).
    // Global, sehingga dua jadwal yang kebetulan jatuh pada menit yang sama
    // tidak dapat membuat dua siklus pada menit tersebut.
    static int64_t   _lastScheduledSlot;
};
