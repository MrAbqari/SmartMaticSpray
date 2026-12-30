#pragma once

#include <Arduino.h>
#include "config.h"

// =============================================================================
// SprayController — Kontrol MOSFET & Motor DC
// =============================================================================

class SprayController {
public:
    // Inisialisasi pin MOSFET
    static void init();

    // Trigger spray dari sumber tertentu.
    // Mengembalikan false jika sedang spraying (mutex).
    // src: "manual" / "schedule:Label" / "default_interval"
    static bool spray(const String& source);

    // Update timer motor (dipanggil setiap iterasi loop)
    static void update(uint32_t now);

    // Status
    static bool     isSpraying();
    static uint32_t getLastSprayTs();
    static String   getLastSource();

private:
    static volatile bool _isSpraying;
    static uint32_t      _sprayStartMs;
    static uint32_t      _lastSprayTs;
    static String        _lastSource;
};
