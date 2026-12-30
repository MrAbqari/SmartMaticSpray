#pragma once

#include <Arduino.h>
#include "config.h"

// =============================================================================
// RefillMonitor — Estimasi Sisa Refill Pewangi
// =============================================================================

class RefillMonitor {
public:
    // Dipanggil setiap kali Spray_Action dieksekusi
    static void onSpray();

    // Persentase sisa refill (0–100)
    static int getPercent();

    // Estimasi jumlah semprot yang tersisa
    static int getRemainingCount();

    // Reset counter setelah ganti refill baru
    // capacityMl: 225 atau 160
    static void reset(int capacityMl);

    // Apakah refill hampir habis (<REFILL_LOW_THRESHOLD%)
    static bool isLow();

private:
    // Hitung max sprays dari kapasitas (ml)
    static uint16_t mlToMaxSprays(int ml);
};
