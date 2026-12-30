#pragma once

#include <Arduino.h>
#include "config.h"

// =============================================================================
// BatteryMonitor — Estimasi Sisa Baterai via ADC
// =============================================================================

class BatteryMonitor {
public:
    // Inisialisasi ADC
    static void init();

    // Update pembacaan ADC (dipanggil setiap BATT_UPDATE_MS)
    static void update(uint32_t now);

    // Persentase baterai (0–100), atau -1 jika tidak terdeteksi
    static int getPercent();

    // Tegangan baterai aktual (Volt)
    static float getVoltage();

    // Estimasi sisa waktu operasional (jam) berdasarkan Power_Mode
    static uint32_t getEstHours();

    // Apakah baterai low (<BATT_LOW_THRESHOLD%)
    static bool isLow();

    // Apakah baterai kritis (<BATT_CRITICAL_PCT%)
    static bool isCritical();

private:
    // Baca ADC dan update _percent dan _voltage
    static void _update();

    // Baca ADC dengan averaging
    static int _readADC();

    static int      _percent;
    static float    _voltage;
    static uint32_t _lastUpdateMs;
};
