#pragma once

#include <Arduino.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include "config.h"
#include "storage.h"

// =============================================================================
// WebServer — REST API + Autentikasi + Keamanan
// =============================================================================

struct Session {
    String   token;
    uint32_t expiresMs;
};

struct RateLimitEntry {
    uint8_t  failCount;
    uint32_t windowStartMs;
};

// Global flag — diset true saat ada request Web App masuk (digunakan oleh LEDController)
extern volatile bool gWebAppActive;

class WebServer {
public:
    // Inisialisasi server dan daftarkan semua route.
    // Bind/listen port 80 dilakukan setelah interface WiFi STA benar-benar tersedia.
    static void init();

    // Pastikan HTTP server sudah listen. Bisa dipakai untuk AP provisioning
    // maupun STA. Fungsi ini tidak membuka WiFi dan tidak melakukan koneksi.
    static bool ensureServerStarted();

    // Pastikan HTTP server benar-benar READY pada interface WiFi STA.
    // Gate ini memverifikasi: STA connected + IP + mDNS + HTTP server
    // sudah begin/listen. Tidak menggunakan self-HTTP health probe.
    static bool ensureNetworkReady();

    // Verifikasi HTTP FINAL tepat sebelum motor diizinkan ON.
    // Tidak membuat/menyimpan permit global agar tidak ada state stale dari
    // fase preparation yang dapat memicu spray.
    static bool verifyReadyNow();

    // Invalidasi state Web/HTTP ketika WiFi dimatikan atau berganti koneksi.
    static void resetNetworkReady();

    // Tandai ada aktivitas Web App (untuk PowerManager)
    static void notifyActivity();

    // Web/HTTP service benar-benar ready pada koneksi STA saat ini.
    static bool isReady();

private:
    // -------------------------------------------------------------------------
    // Autentikasi & Keamanan
    // -------------------------------------------------------------------------

    // Validasi session token dari request (header atau cookie)
    static bool validateSession(AsyncWebServerRequest* req);

    // Buat session token baru menggunakan esp_random()
    static String createSession();

    // Hapus session token
    static void invalidateSession(const String& token);

    // Simpan semua session aktif ke LittleFS (/sessions.json)
    static void saveSessions();

    // Muat session dari LittleFS (dipanggil saat init)
    static void loadSessions();

    // Cek rate limit untuk IP tertentu
    // Mengembalikan true jika request diizinkan, false jika diblokir
    static bool checkRateLimit(const String& ip);

    // Catat percobaan login gagal
    static void recordFailedLogin(const String& ip);

    // Tambahkan security headers ke response
    static void addSecurityHeaders(AsyncWebServerResponse* res);

    // Validasi panjang dan karakter string input
    static bool isValidString(const String& s, size_t maxLen);

    static bool _ready;
    static bool _serverStarted;

    // -------------------------------------------------------------------------
    // Route Handlers — Publik (tanpa auth)
    // -------------------------------------------------------------------------
    static void handleRoot(AsyncWebServerRequest* req);
    static void handleLogin(AsyncWebServerRequest* req);
    static void handleApiLogin(AsyncWebServerRequest* req, uint8_t* data, size_t len);

    // -------------------------------------------------------------------------
    // Route Handlers — Terproteksi (butuh auth)
    // -------------------------------------------------------------------------
    static void handleApiLogout(AsyncWebServerRequest* req);
    static void handleApiStatus(AsyncWebServerRequest* req);
    static void handleApiSyncTime(AsyncWebServerRequest* req, uint8_t* data, size_t len);
    static void handleApiSpray(AsyncWebServerRequest* req);
    static void handleApiMaster(AsyncWebServerRequest* req, uint8_t* data, size_t len);

    // Schedule CRUD
    static void handleGetSchedules(AsyncWebServerRequest* req);
    // handlePostSchedule, handlePutSchedule, handleDeleteSchedule,
    // handlePatchScheduleStatus — digantikan oleh /api/schedule-op handler di init()

    // Default Interval
    static void handleGetDefaultInterval(AsyncWebServerRequest* req);
    static void handlePostDefaultInterval(AsyncWebServerRequest* req, uint8_t* data, size_t len);

    // Settings
    static void handleGetSettings(AsyncWebServerRequest* req);
    static void handlePostSettings(AsyncWebServerRequest* req, uint8_t* data, size_t len);

    // Refill
    static void handleRefillReset(AsyncWebServerRequest* req, uint8_t* data, size_t len);

    // Activity Log
    static void handleGetActivityLog(AsyncWebServerRequest* req);
    static void handleDeleteActivityLog(AsyncWebServerRequest* req);

    // WiFi Reset
    static void handleWifiReset(AsyncWebServerRequest* req);

    // -------------------------------------------------------------------------
    // Helper
    // -------------------------------------------------------------------------
    static void sendJson(AsyncWebServerRequest* req, int code, const JsonDocument& doc);
    static void sendError(AsyncWebServerRequest* req, int code, const char* msg);

    // -------------------------------------------------------------------------
    // State
    // -------------------------------------------------------------------------
    static AsyncWebServer  _server;
    static Session         _sessions[AUTH_MAX_SESSIONS];
    static RateLimitEntry  _rateLimits[16];  // Max 16 IP berbeda di-track
    static uint8_t         _rateLimitCount;
    static uint32_t        _lastHealthCheckMs;
    static uint32_t        _networkReadySinceMs;

};
