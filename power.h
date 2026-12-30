#pragma once

#include <Arduino.h>
#include "config.h"
#include "storage.h"
#include "spray.h"

// =============================================================================
// PowerManager — Manajemen Daya (Active / Balanced / Max_Save)
// =============================================================================

class PowerManager {
public:
    // Inisialisasi power mode dari settings
    static void init();

    // Update power state (dipanggil setiap 1 detik dari loop)
    static void update(uint32_t now);

    // Catat aktivitas Web App (reset inactivity timer)
    static void onWebActivity();

    // Nyalakan WiFi kembali (dari tombol fisik atau sebelum jadwal)
    static void wakeWifi();

    // Pastikan WiFi tersedia untuk scheduler tanpa langsung membuka hotspot.
    // Digunakan sebelum spray otomatis.
    static bool ensureWifiForSchedule();

    // Apakah WiFi sedang aktif
    static bool isWifiOn();

    // Getter/setter Power_Mode
    static PowerMode getMode();
    static void setMode(PowerMode m);

private:
    // Light Sleep singkat untuk hemat CPU (Max_Save mode saat WiFi mati)
    static void enterLightSleep(uint32_t durationMs);

    // Matikan WiFi total (Max_Save mode)
    static void disableWifi();


    static uint32_t _lastActivityMs;
    static bool     _wifiOn;
    static uint32_t _lastWifiWakeMs;  // Untuk periodik wake di Max_Save
};
