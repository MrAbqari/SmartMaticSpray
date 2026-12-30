#pragma once

#include <Arduino.h>
#include "config.h"

// =============================================================================
// LEDController — Indikator Status RGB (Non-blocking FSM)
// =============================================================================

struct LEDColor {
    bool r, g, b;
};

struct LEDPattern {
    LEDColor color;
    uint32_t onMs;      // Durasi nyala (ms), 0 = mati total
    uint32_t offMs;     // Durasi mati (ms)
    uint8_t  blinks;    // Jumlah blink per siklus (0 = solid/continuous)
    uint32_t pauseMs;   // Jeda setelah blinks selesai (ms)
};

// Warna-warna yang digunakan
namespace LEDColors {
    constexpr LEDColor OFF     = {false, false, false};
    constexpr LEDColor RED     = {true,  false, false};
    constexpr LEDColor GREEN   = {false, true,  false};
    constexpr LEDColor BLUE    = {false, false, true };
    constexpr LEDColor WHITE   = {true,  true,  true };
    constexpr LEDColor YELLOW  = {true,  true,  false};
    constexpr LEDColor MAGENTA = {true,  false, true };
}

class LEDController {
public:
    // Inisialisasi pin GPIO LED
    static void init();

    // Update LED state (dipanggil setiap iterasi loop — non-blocking)
    static void update(uint32_t now);

private:
    // Evaluasi kondisi sistem dan pilih pattern dengan prioritas tertinggi
    static LEDPattern computePattern();

    // Terapkan pattern ke GPIO berdasarkan waktu
    static void applyPattern(const LEDPattern& p, uint32_t now);

    // Set warna LED langsung ke GPIO
    static void setColor(const LEDColor& c);

    static uint32_t _cycleStartMs;  // Awal siklus blink saat ini
    static uint8_t  _blinkCount;    // Blink ke-berapa dalam siklus
    static bool     _ledOn;         // Status LED saat ini
    static LEDPattern _currentPattern;
};
