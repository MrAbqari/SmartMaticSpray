#include "battery.h"
#include "storage.h"

// =============================================================================
// Static member definitions
// =============================================================================
int      BatteryMonitor::_percent      = -1;
float    BatteryMonitor::_voltage      = 0.0f;
uint32_t BatteryMonitor::_lastUpdateMs = 0;

// Estimasi konsumsi arus per power mode (mA)
// Berdasarkan datasheet ESP32-C3 + motor DC pewangi
static const float CURRENT_ACTIVE_MA   = 80.0f;  // WiFi aktif penuh
static const float CURRENT_BALANCED_MA = 20.0f;  // Modem Sleep
static const float CURRENT_MAX_SAVE_MA = 3.0f;   // WiFi off

// =============================================================================
// Public Methods
// =============================================================================

void BatteryMonitor::init() {
    analogReadResolution(12);          // 12-bit (0–4095)
    analogSetAttenuation(ADC_11db);    // Range 0–3.3V

    // Baca langsung saat init agar nilai tersedia sebelum loop pertama
    _update();
    _lastUpdateMs = millis();  // reset timer agar update berikutnya 30 detik lagi
    Serial.printf("[Battery] Init OK — %.2fV (%d%%)\n", _voltage, _percent);
}

void BatteryMonitor::update(uint32_t now) {
    if (now - _lastUpdateMs < BATT_UPDATE_MS) return;
    _lastUpdateMs = now;
    _update();

    // Proteksi overdischarge: jika persen tampilan = 0 (aktual ≤ 20%)
    // matikan master switch secara otomatis
    if (_percent == 0) {
        Settings& cfg = StorageManager::getSettings();
        if (cfg.master) {
            cfg.master = false;
            StorageManager::saveSettings();
            Serial.println("[Battery] KRITIS — Master switch dimatikan untuk proteksi baterai!");
        }
    }
}

int BatteryMonitor::getPercent() {
    return _percent;
}

float BatteryMonitor::getVoltage() {
    return _voltage;
}

uint32_t BatteryMonitor::getEstHours() {
    if (_percent <= 0) return 0;

    float currentMa;
    switch (StorageManager::getSettings().powerMode) {
        case PowerMode::ACTIVE:   currentMa = CURRENT_ACTIVE_MA;   break;
        case PowerMode::MAX_SAVE: currentMa = CURRENT_MAX_SAVE_MA; break;
        default:                  currentMa = CURRENT_BALANCED_MA; break;
    }

    // Kapasitas efektif yang bisa dipakai (di atas threshold display-zero)
    // Range tampilan: BATT_V_DISPLAY_ZERO (0%) → BATT_V_FULL (100%)
    float remainingMah = BATT_CAPACITY_MAH * (_percent / 100.0f);
    return (uint32_t)(remainingMah / currentMa);
}

bool BatteryMonitor::isLow() {
    // Tampil warning jika percent tampilan < BATT_LOW_THRESHOLD
    return _percent >= 0 && _percent < BATT_LOW_THRESHOLD;
}

bool BatteryMonitor::isCritical() {
    // Kritis jika percent tampilan = 0 (aktual ≤ 20%)
    return _percent >= 0 && _percent <= BATT_CRITICAL_PCT;
}

// =============================================================================
// Private Methods
// =============================================================================

void BatteryMonitor::_update() {
    int raw = _readADC();

    // Konversi ADC raw → tegangan di ADC pin
    float vAdc  = ((float)raw / BATT_ADC_MAX) * BATT_ADC_REF;

    // Konversi tegangan ADC → tegangan baterai aktual (kompensasi voltage divider)
    float vBatt = vAdc * BATT_VD_FACTOR;
    _voltage    = vBatt;

    // Mapping tegangan → persentase TAMPILAN
    // - Di bawah BATT_V_DISPLAY_ZERO (6.48V, aktual 20%) → tampil 0%, master OFF
    // - Di atas BATT_V_FULL (8.4V) → clamp ke 100%
    // - Range tampilan: BATT_V_DISPLAY_ZERO (0%) ... BATT_V_FULL (100%)
    if (vBatt < BATT_V_EMPTY - 0.2f) {
        // Tegangan sangat rendah / tidak terdeteksi / tidak ada baterai
        _percent = -1;
    } else if (vBatt <= BATT_V_DISPLAY_ZERO) {
        // Aktual ≤ 20% → tampilkan 0% (zona proteksi overdischarge)
        _percent = 0;
    } else if (vBatt >= BATT_V_FULL) {
        _percent = 100;
    } else {
        // Interpolasi linear dari BATT_V_DISPLAY_ZERO (0%) ke BATT_V_FULL (100%)
        float pct = (vBatt - BATT_V_DISPLAY_ZERO) / (BATT_V_FULL - BATT_V_DISPLAY_ZERO) * 100.0f;
        _percent  = (int)constrain(pct, 0.0f, 100.0f);
    }

    Serial.printf("[Battery] ADC raw: %d, V_batt: %.2fV, display: %d%%\n",
                  raw, vBatt, _percent);
}

int BatteryMonitor::_readADC() {
    // Averaging BATT_ADC_SAMPLES kali untuk mengurangi noise ADC
    long sum = 0;
    for (int i = 0; i < BATT_ADC_SAMPLES; i++) {
        sum += analogRead(PIN_ADC_BATT);
    }
    return (int)(sum / BATT_ADC_SAMPLES);
}
