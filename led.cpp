#include "led.h"
#include "storage.h"
#include "spray.h"
#include "battery.h"
#include "refill.h"
#include "wifi_manager.h"

// Deklarasi extern untuk flag Web App aktif (didefinisikan di web_server.cpp)
extern volatile bool gWebAppActive;

// =============================================================================
// Static member definitions
// =============================================================================
uint32_t   LEDController::_cycleStartMs   = 0;
uint8_t    LEDController::_blinkCount     = 0;
bool       LEDController::_ledOn          = false;
LEDPattern LEDController::_currentPattern = {{false,false,false}, 0, 0, 0, 0};

// =============================================================================
// Public Methods
// =============================================================================

void LEDController::init() {
    // PIN_LED_R/G/B tidak terpasang di hardware ini — skip pinMode
    // Logic LEDController tetap berjalan untuk keperluan future use
    Serial.println("[LED] LEDController init OK (no LED hardware)");
}

void LEDController::update(uint32_t now) {
    LEDPattern p = computePattern();

    // Reset siklus jika pattern berubah
    if (memcmp(&p, &_currentPattern, sizeof(LEDPattern)) != 0) {
        _currentPattern = p;
        _cycleStartMs   = now;
        _blinkCount     = 0;
        _ledOn          = false;
    }

    applyPattern(p, now);
}

// =============================================================================
// Private Methods
// =============================================================================

LEDPattern LEDController::computePattern() {
    // Prioritas 0 (tertinggi): Error kritis — WiFi gagal 3×
    if (WiFiManager::getState() == WiFiState::ERROR) {
        return {LEDColors::RED, 0, 0, 0, 0};  // Solid merah (onMs=0 = solid)
    }

    // Prioritas 1: Spray_Action berlangsung — putih solid
    if (SprayController::isSpraying()) {
        return {LEDColors::WHITE, 0, 0, 0, 0};  // Solid putih
    }

    // Prioritas 2: Baterai low (<20%) — merah blink 2×
    if (BatteryMonitor::isLow()) {
        return {LEDColors::RED, 100, 100, 2, 3000};
    }

    // Prioritas 3: Refill hampir habis (<15%) — magenta blink 2×
    if (RefillMonitor::isLow()) {
        return {LEDColors::MAGENTA, 100, 100, 2, 3000};
    }

    // Prioritas 4: Provisioning_Mode — kuning blink sedang
    if (WiFiManager::getState() == WiFiState::PROVISIONING) {
        return {LEDColors::YELLOW, 500, 500, 0, 0};  // Continuous blink
    }

    // Prioritas 5: Web App diakses — biru blink cepat
    if (gWebAppActive) {
        return {LEDColors::BLUE, 100, 500, 0, 0};  // Continuous blink
    }

    // Prioritas 6: Normal (WiFi OK + Master ON) — hijau blink lambat
    if (WiFiManager::isConnected() && StorageManager::getSettings().master) {
        return {LEDColors::GREEN, 200, 3000, 0, 0};  // Continuous blink
    }

    // Prioritas 7: Master OFF atau Max_Save WiFi off — mati total
    return {LEDColors::OFF, 0, 0, 0, 0};
}

void LEDController::applyPattern(const LEDPattern& p, uint32_t now) {
    // Mati total
    if (p.color.r == false && p.color.g == false && p.color.b == false) {
        setColor(LEDColors::OFF);
        return;
    }

    // Solid (onMs == 0 berarti selalu nyala)
    if (p.onMs == 0) {
        setColor(p.color);
        return;
    }

    uint32_t elapsed = now - _cycleStartMs;

    if (p.blinks == 0) {
        // Continuous blink (on/off berulang tanpa batas)
        uint32_t period = p.onMs + p.offMs;
        bool on = (elapsed % period) < p.onMs;
        setColor(on ? p.color : LEDColors::OFF);
    } else {
        // Blink N× lalu pause
        uint32_t blinkPeriod = p.onMs + p.offMs;
        uint32_t totalBlinks = (uint32_t)p.blinks * blinkPeriod;
        uint32_t fullCycle   = totalBlinks + p.pauseMs;

        uint32_t pos = elapsed % fullCycle;

        if (pos < totalBlinks) {
            // Dalam fase blink
            bool on = (pos % blinkPeriod) < p.onMs;
            setColor(on ? p.color : LEDColors::OFF);
        } else {
            // Dalam fase pause
            setColor(LEDColors::OFF);
        }
    }
}

void LEDController::setColor(const LEDColor& c) {
    // PIN_LED_R/G/B tidak terpasang — tidak ada digitalWrite
    (void)c;
}
