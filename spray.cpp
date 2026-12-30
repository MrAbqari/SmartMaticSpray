#include "spray.h"
#include "storage.h"
#include "refill.h"
#include "time_manager.h"
#include "wifi_manager.h"
#include "web_server.h"

// =============================================================================
// Static member definitions
// =============================================================================
volatile bool SprayController::_isSpraying = false;
uint32_t      SprayController::_sprayStartMs = 0;
uint32_t      SprayController::_lastSprayTs  = 0;
String        SprayController::_lastSource   = "";

// =============================================================================
// Public Methods
// =============================================================================

void SprayController::init() {
    pinMode(PIN_MOSFET, OUTPUT);
    digitalWrite(PIN_MOSFET, LOW);  // Pastikan motor mati saat boot
    Serial.println("[Spray] SprayController init OK");
}

bool SprayController::spray(const String& source) {
    // FINAL SAFETY GATE DI LEVEL MOTOR.
    // Ini adalah pagar terakhir: scheduler boleh salah/berubah state, motor
    // tetap tidak boleh ON sebelum WiFi + NTP + mDNS + HTTP Web READY pada saat yang sama.
    // Tidak ada caller yang dapat menyalakan motor bila salah satu syarat wajib
    // gagal. Fungsi ini TIDAK mencoba koneksi; persiapan blocking dilakukan oleh
    // Scheduler/WebServer sebelumnya. Di sini hanya verifikasi kondisi terakhir.
    // Mutex dulu: jangan menghabiskan permit jika motor masih aktif.
    if (_isSpraying) {
        Serial.println("[Spray] Ditolak — sedang spraying");
        return false;
    }

    // HARD GATE #1: koneksi dan waktu wajib sudah valid.
    if (!WiFiManager::isConnected() ||
        !TimeManager::isNTPSynced() ||
        !WiFiManager::isMDNSReady()) {
        Serial.println("[Spray] DITOLAK — WiFi + NTP + mDNS belum READY");
        return false;
    }

    // HARD GATE #2: FINAL WEB CHECK dilakukan tepat di sini, sebelum motor ON.
    // Tidak ada self-HTTP probe. Yang diverifikasi adalah state WiFi + mDNS +
    // HTTP server listener pada koneksi STA saat ini. Untuk spray manual, request
    // Web App yang sedang diproses sudah menjadi bukti bahwa HTTP dapat diakses.
    if (!WebServer::verifyReadyNow()) {
        Serial.println("[Spray] DITOLAK FINAL HARD GATE — WEB belum benar-benar READY");
        return false;
    }

    // Recheck singkat setelah probe. Tidak ada operasi blocking di antara gate
    // ini dan digitalWrite(HIGH).
    if (!WiFiManager::isConnected() ||
        !TimeManager::isNTPSynced() ||
        !WiFiManager::isMDNSReady() ||
        !WebServer::isReady()) {
        Serial.println("[Spray] DITOLAK — state berubah setelah FINAL WEB CHECK");
        return false;
    }

    _isSpraying    = true;
    _sprayStartMs  = millis();
    _lastSprayTs   = (uint32_t)(time(nullptr));
    _lastSource    = source;

    // Aktifkan MOSFET SEGERA setelah final gate. Tidak ada operasi flash di
    // antara bukti Web READY dan pulse motor.
    digitalWrite(PIN_MOSFET, HIGH);
    Serial.printf("[Spray] Mulai spray dari '%s', durasi %dms\n",
                  source.c_str(), StorageManager::getSettings().sprayMs);

    // Semua filesystem write dilakukan SETELAH MOSFET ON. Ini menjaga jeda
    // antara final web proof dan pulse motor seminimal mungkin serta mengurangi
    // risiko watchdog reset saat flash sedang ditulis.
    TimeManager::saveTime();
    StorageManager::appendActivityLog(_lastSprayTs, source);
    RefillMonitor::onSpray();

    return true;
}

void SprayController::update(uint32_t now) {
    if (!_isSpraying) return;

    uint16_t duration = StorageManager::getSettings().sprayMs;

    // Batas maksimum absolut: 6 detik, tidak peduli setting
    // Mencegah motor terus jalan jika ada bug atau setting ekstrem
    const uint16_t MAX_SAFE_MS = 6000;
    uint16_t safeDuration = (duration < MAX_SAFE_MS) ? duration : MAX_SAFE_MS;

    if (now - _sprayStartMs >= safeDuration) {
        digitalWrite(PIN_MOSFET, LOW);
        _isSpraying = false;
        Serial.printf("[Spray] Spray selesai (%dms)\n", safeDuration);
    }
}

bool SprayController::isSpraying() {
    return _isSpraying;
}

uint32_t SprayController::getLastSprayTs() {
    return _lastSprayTs;
}

String SprayController::getLastSource() {
    return _lastSource;
}
