#include "wifi_manager.h"
#include "storage.h"
#include "led.h"
#include "power.h"
#include "time_manager.h"
#include "web_server.h"
#include <ESPmDNS.h>
#include <esp_task_wdt.h>

// =============================================================================
// Static member definitions
// =============================================================================
WiFiState WiFiManager::_state               = WiFiState::BOOT;
uint8_t   WiFiManager::_retryCount          = 0;
uint8_t   WiFiManager::_scheduleFailureCount = 0;
uint32_t  WiFiManager::_lastRetryMs         = 0;
uint32_t  WiFiManager::_provisioningStartMs = 0;
uint32_t  WiFiManager::_connectStartMs      = 0;
bool      WiFiManager::_mdnsReady            = false;

// =============================================================================
// Public Methods
// =============================================================================

/**
 * init() — Cek credentials di storage, pilih mode otomatis.
 * Req 1.1, 2.1
 */
void WiFiManager::init() {
    // Bersihkan state WiFi sebelumnya
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    delay(100);  // Beri waktu hardware reset (hanya di init, bukan di loop)

    String ssid, password;
    if (StorageManager::loadWifi(ssid, password) && ssid.length() > 0) {
        Serial.println("[WiFi] Credentials ditemukan, mencoba STA mode...");
        startSTA();
    } else {
        Serial.println("[WiFi] Tidak ada credentials, masuk Provisioning Mode");
        startProvisioning();
    }
}

/**
 * startProvisioning() — Buat hotspot SmartSpray-Setup dengan password dari config.h.
 * Req 2.1, 2.3
 */
void WiFiManager::startProvisioning() {
    // Bersihkan state WiFi sebelumnya sebelum switch mode
    if (_mdnsReady) {
        MDNS.end();
        _mdnsReady = false;
    }
    WebServer::resetNetworkReady();
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);

    _state = WiFiState::PROVISIONING;
    _provisioningStartMs = millis();

    // Gunakan AP credentials dari settings (bisa diubah via web)
    Settings& cfg = StorageManager::getSettings();
    const char* apSsid = cfg.apSsid.isEmpty() ? AP_SSID : cfg.apSsid.c_str();
    const char* apPass = cfg.apPassword.c_str();

    // Set hostname untuk identifikasi di jaringan
    WiFi.setHostname("SmartSpray");

    WiFi.mode(WIFI_AP);
    // Password kosong = open network, minimal 8 karakter jika ada password
    if (strlen(apPass) >= 8) {
        WiFi.softAP(apSsid, apPass);
    } else {
        WiFi.softAP(apSsid);
    }

    // Web server tetap harus tersedia pada hotspot provisioning.
    WebServer::ensureServerStarted();

    Serial.println("[WiFi] Provisioning Mode aktif");
    Serial.printf("[WiFi] SSID: %s\n", apSsid);
    Serial.printf("[WiFi] IP: %s\n", WiFi.softAPIP().toString().c_str());
}

/**
 * connectSavedWiFi() — Koneksi STA secara BLOCKING.
 *
 * allowProvisioning=true  : perilaku normal/boot lama; setelah seluruh retry
 *                           gagal, langsung masuk Provisioning.
 * allowProvisioning=false : dipakai scheduler; setelah seluruh retry sesi ini
 *                            gagal, TIDAK langsung masuk Provisioning. Scheduler
 *                            diberi kesempatan mencoba lagi pada jadwal/sesi
 *                            berikutnya. Provisioning baru dibuka setelah
 *                            beberapa sesi gagal berturut-turut.
 */
bool WiFiManager::connectSavedWiFi(bool allowProvisioning) {
    String ssid, password;
    if (!StorageManager::loadWifi(ssid, password) || ssid.length() == 0) {
        Serial.println("[WiFi] Tidak ada credentials tersimpan");
        _state = WiFiState::ERROR;
        _retryCount = 0;
        if (allowProvisioning) {
            startProvisioning();
        } else {
            if (_scheduleFailureCount < 255) ++_scheduleFailureCount;
            Serial.printf("[WiFi] Sesi scheduler tanpa credentials %u/%u\n",
                          _scheduleFailureCount,
                          WIFI_SCHEDULE_PROVISIONING_AFTER_FAILURES);
            if (_scheduleFailureCount >= WIFI_SCHEDULE_PROVISIONING_AFTER_FAILURES) {
                _scheduleFailureCount = 0;
                startProvisioning();
            }
        }
        return false;
    }

    if (_mdnsReady) {
        MDNS.end();
        _mdnsReady = false;
    }
    WebServer::resetNetworkReady();
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    delay(100);

    _state = WiFiState::CONNECTING;
    _retryCount = 0;

    WiFi.setHostname("SmartSpray");
    WiFi.mode(WIFI_STA);

    for (_retryCount = 1; _retryCount <= WIFI_MAX_RETRIES; ++_retryCount) {
        Serial.printf("[WiFi] Percobaan koneksi %u/%u ke '%s'...\n",
                      _retryCount, WIFI_MAX_RETRIES, ssid.c_str());

        WiFi.disconnect(true);
        delay(100);
        WiFi.mode(WIFI_STA);
        WiFi.begin(ssid.c_str(), password.c_str());

        _connectStartMs = millis();
        while (WiFi.status() != WL_CONNECTED &&
               (millis() - _connectStartMs) < WIFI_CONNECT_TIMEOUT_MS) {
            esp_task_wdt_reset();
            delay(100);
        }

        if (WiFi.status() == WL_CONNECTED) {
            _state = WiFiState::NORMAL;
            _retryCount = 0;
            _scheduleFailureCount = 0;  // Satu koneksi sukses mereset kegagalan beruntun.
            Serial.printf("[WiFi] Terhubung! IP: %s\n", WiFi.localIP().toString().c_str());

            // mDNS HARUS benar-benar aktif sebagai bagian dari gate Web.
            if (!ensureMDNSReady()) {
                Serial.println("[WiFi] mDNS belum aktif — koneksi STA tidak dianggap WEB READY");
            }

            // Hanya start listener di sini. Health probe HTTP TIDAK dilakukan
            // saat proses koneksi STA masih berada di setup(); pemeriksaan readiness
            // dilakukan setelah loop utama berjalan agar AsyncTCP dapat melayani /health.
            WebServer::ensureServerStarted();
            return true;
        }

        Serial.printf("[WiFi] Timeout percobaan %u/%u\n",
                      _retryCount, WIFI_MAX_RETRIES);
    }

    // Semua percobaan dalam 1 sesi gagal.
    if (_mdnsReady) {
        MDNS.end();
        _mdnsReady = false;
    }
    WebServer::resetNetworkReady();
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    _retryCount = 0;
    _state = WiFiState::ERROR;

    if (allowProvisioning) {
        Serial.println("[WiFi] Gagal seluruh retry normal — masuk Provisioning Mode");
        startProvisioning();
        return false;
    }

    // Jalur scheduler: JANGAN langsung menyalakan hotspot setelah 1 sesi gagal.
    if (_scheduleFailureCount < 255) {
        ++_scheduleFailureCount;
    }
    Serial.printf("[WiFi] Sesi koneksi scheduler gagal %u/%u\n",
                  _scheduleFailureCount,
                  WIFI_SCHEDULE_PROVISIONING_AFTER_FAILURES);

    if (_scheduleFailureCount >= WIFI_SCHEDULE_PROVISIONING_AFTER_FAILURES) {
        Serial.println("[WiFi] Tidak menemukan WiFi tersimpan setelah kegagalan berulang — Provisioning Mode");
        _scheduleFailureCount = 0;
        startProvisioning();
    }

    return false;
}

/**
 * startSTA() — Koneksi WiFi secara BLOCKING untuk mode normal.
 * Setelah WIFI_MAX_RETRIES gagal, langsung masuk Provisioning seperti alur
 * startup/manual yang sudah ada.
 */
void WiFiManager::startSTA() {
    (void)connectSavedWiFi(true);
}

/**
 * startSTAForSchedule() — Koneksi WiFi khusus scheduler.
 * Dalam 1 sesi: hingga WIFI_MAX_RETRIES percobaan.
 * Kegagalan sesi TIDAK langsung membuka hotspot; scheduler boleh mencoba lagi
 * pada kesempatan/jadwal berikutnya. Hotspot baru dibuka setelah batas
 * WIFI_SCHEDULE_PROVISIONING_AFTER_FAILURES tercapai.
 */
bool WiFiManager::startSTAForSchedule() {
    return connectSavedWiFi(false);
}

/**
 * checkReconnect() — Dipanggil dari loop.
 *
 * Tidak ada lagi state CONNECTING non-blocking. Jika STA terputus, fungsi ini
 * langsung mencoba koneksi secara blocking. Jika seluruh percobaan gagal,
 * startSTA() membawa perangkat ke Provisioning Mode/hotspot seperti alur lama.
 */
void WiFiManager::checkReconnect(uint32_t now) {
    (void)now;

    // Jika WiFi sengaja dimatikan oleh PowerManager (Max_Save idle),
    // JANGAN menyalakannya kembali dari sini. PowerManager yang menentukan
    // kapan wake, yaitu maksimal 3 menit sebelum jadwal atau saat diperlukan.
    if (!PowerManager::isWifiOn() && _state != WiFiState::PROVISIONING) {
        return;
    }

    if (_state == WiFiState::PROVISIONING) {
        // Timeout provisioning tetap mengikuti alur yang sudah ada.
        if (millis() - _provisioningStartMs >= PROVISIONING_TIMEOUT_MS) {
            Serial.println("[WiFi] Provisioning timeout 10 menit, restart...");
            ESP.restart();
        }
        return;
    }

    if (WiFi.status() == WL_CONNECTED) {
        if (_state != WiFiState::NORMAL) {
            _state = WiFiState::NORMAL;
            Serial.println("[WiFi] Status: NORMAL");
        }
        return;
    }

    Serial.println("[WiFi] Koneksi terputus — invalidasi Web READY lalu memaksa koneksi ulang (blocking)...");
    WebServer::resetNetworkReady();
    startSTA();

    // Setelah reconnect berhasil, waktu wajib disinkronkan lagi sebelum
    // scheduler boleh melakukan spray otomatis. HTTP readiness diverifikasi
    // setelah NTP agar urutan persiapan tetap konsisten.
    if (WiFi.status() == WL_CONNECTED) {
        bool synced = TimeManager::syncFromNTP();
        WebServer::ensureNetworkReady();
        if (synced) {
            Serial.println("[WiFi] Reconnect + NTP sync OK");
        } else {
            Serial.println("[WiFi] Reconnect OK, tetapi NTP gagal — spray otomatis ditahan");
        }
    }
}

/**
 * resetCredentials() — Hapus /wifi.json dan restart ke Provisioning_Mode.
 * Req 1.6, 2.7
 */
void WiFiManager::resetCredentials() {
    Serial.println("[WiFi] Reset credentials, masuk Provisioning Mode");
    StorageManager::clearWifi();
    WiFi.disconnect(true);
    startProvisioning();
}

bool WiFiManager::isConnected() {
    return WiFi.status() == WL_CONNECTED;
}

WiFiState WiFiManager::getState() {
    return _state;
}

String WiFiManager::getLocalIP() {
    if (_state == WiFiState::PROVISIONING) {
        return WiFi.softAPIP().toString();
    }
    return WiFi.localIP().toString();
}

WiFiMode_t WiFiManager::getMode() {
    return WiFi.getMode();
}

bool WiFiManager::isMDNSReady() {
    return _mdnsReady && WiFiManager::isConnected();
}

bool WiFiManager::ensureMDNSReady() {
    if (!isConnected()) {
        _mdnsReady = false;
        return false;
    }

    IPAddress ip = WiFi.localIP();
    if (ip == IPAddress(0, 0, 0, 0)) {
        _mdnsReady = false;
        return false;
    }

    if (_mdnsReady) return true;

    for (uint8_t mdnsTry = 1; mdnsTry <= 3; ++mdnsTry) {
        if (MDNS.begin("smartspray")) {
            MDNS.addService("http", "tcp", 80);
            _mdnsReady = true;
            Serial.println("[WiFi] mDNS aktif: http://smartspray.local");
            return true;
        }
        Serial.printf("[WiFi] mDNS gagal, retry %u/3\n", mdnsTry);
        delay(100);
        esp_task_wdt_reset();
    }

    _mdnsReady = false;
    return false;
}
