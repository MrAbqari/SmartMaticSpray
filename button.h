#pragma once

#include <Arduino.h>
#include "config.h"

// =============================================================================
// ButtonHandler — Push Button Multi-fungsi dengan Debounce
// =============================================================================

class ButtonHandler {
public:
    // Inisialisasi pin button
    static void init();

    // Cek state button (dipanggil setiap 50ms dari loop)
    static void check(uint32_t now);
};
