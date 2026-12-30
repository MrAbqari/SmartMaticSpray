#include "web_server.h"
#include "storage.h"
#include "spray.h"
#include "battery.h"
#include "refill.h"
#include "wifi_manager.h"
#include "power.h"
#include "time_manager.h"
#include "scheduler.h"
#include "web_content.h"
#include <LittleFS.h>
#include <esp_system.h>
#include <esp_task_wdt.h>
#include <WiFiClient.h>

// =============================================================================
// Global flag -- used by LED indicator to signal Web App is active
// =============================================================================
volatile bool gWebAppActive = false;

// Blocking delay helper that continuously feeds the task watchdog.
// Dipakai hanya pada fase readiness; tidak mengubah timing eksternal secara
// berarti, tetapi mencegah loopTask di-reset saat menunggu network settle.
static void watchdogSafeDelay(uint32_t ms) {
    const uint32_t start = millis();
    while ((uint32_t)(millis() - start) < ms) {
        esp_task_wdt_reset();
        uint32_t elapsed = (uint32_t)(millis() - start);
        uint32_t remain = (elapsed < ms) ? (ms - elapsed) : 0;
        uint32_t slice = (remain > 25U) ? 25U : remain;
        if (slice > 0) delay(slice);
        else yield();
    }
    esp_task_wdt_reset();
}

// =============================================================================
// Static member definitions
// =============================================================================
AsyncWebServer  WebServer::_server(80);
bool            WebServer::_ready = false;
bool            WebServer::_serverStarted = false;
Session         WebServer::_sessions[AUTH_MAX_SESSIONS];
RateLimitEntry  WebServer::_rateLimits[16];
uint8_t         WebServer::_rateLimitCount = 0;
uint32_t        WebServer::_lastHealthCheckMs = 0;
uint32_t        WebServer::_networkReadySinceMs = 0;

// Forward declaration — didefinisikan lebih bawah di file ini
static bool parseScheduleFields(JsonObject obj, ScheduleEntry& entry,
                                 String& errMsg,
                                 bool (*validStr)(const String&, size_t));

// =============================================================================
// init() -- Register all routes
// =============================================================================
void WebServer::init() {
    _ready = false;
    _lastHealthCheckMs = 0;
    _networkReadySinceMs = 0;
    // Load persisted sessions (agar token tetap valid setelah restart/brownout)
    loadSessions();
    // -------------------------------------------------------------------------
    // Public routes (no auth required)
    // -------------------------------------------------------------------------

    // GET / -- Root page (redirect to /app or /login)
    _server.on("/", HTTP_GET, [](AsyncWebServerRequest* req) {
        handleRoot(req);
    });

    // GET /login -- Login page
    _server.on("/login", HTTP_GET, [](AsyncWebServerRequest* req) {
        handleLogin(req);
    });

    // GET /health -- endpoint internal TANPA auth untuk memastikan HTTP
    // listener benar-benar dapat menerima request di interface STA.
    // Endpoint ini juga dipakai oleh ESP32 sendiri sebagai hard readiness probe.
    _server.on("/health", HTTP_GET, [](AsyncWebServerRequest* req) {
        req->send(200, "text/plain", "SMARTRSPRAY_HTTP_OK");
    });

    // GET /app -- Main Web App (selalu serve, auth dicek oleh JS via API)
    _server.on("/app", HTTP_GET, [](AsyncWebServerRequest* req) {
        notifyActivity();
        req->send("text/html", APP_HTML_LEN,
            [](uint8_t* buf, size_t maxLen, size_t offset) -> size_t {
                esp_task_wdt_reset();  // Cegah watchdog timeout saat serve file besar
                size_t remaining = APP_HTML_LEN - offset;
                size_t toSend = remaining < maxLen ? remaining : maxLen;
                memcpy_P(buf, APP_HTML + offset, toSend);
                return toSend;
            });
    });

    // POST /api/login -- Authentication
    _server.on("/api/login", HTTP_POST,
        [](AsyncWebServerRequest* req) {},
        nullptr,
        [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index, size_t total) {
            if (total > HTTP_MAX_BODY_SIZE) {
                sendError(req, 413, "Request body too large");
                return;
            }
            if (index == 0 && len == total) {
                handleApiLogin(req, data, len);
            }
        }
    );

    // -------------------------------------------------------------------------
    // Protected routes (auth required)
    // -------------------------------------------------------------------------

    // POST /api/logout
    _server.on("/api/logout", HTTP_POST, [](AsyncWebServerRequest* req) {
        handleApiLogout(req);
    });

    // GET /api/status
    _server.on("/api/status", HTTP_GET, [](AsyncWebServerRequest* req) {
        handleApiStatus(req);
    });

    // POST /api/sync-time
    _server.on("/api/sync-time", HTTP_POST,
        [](AsyncWebServerRequest* req) {},
        nullptr,
        [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index, size_t total) {
            if (total > HTTP_MAX_BODY_SIZE) { sendError(req, 413, "Request body too large"); return; }
            if (index == 0 && len == total) handleApiSyncTime(req, data, len);
        }
    );

    // POST /api/spray
    _server.on("/api/spray", HTTP_POST, [](AsyncWebServerRequest* req) {
        handleApiSpray(req);
    });

    // POST /api/master
    _server.on("/api/master", HTTP_POST,
        [](AsyncWebServerRequest* req) {},
        nullptr,
        [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index, size_t total) {
            if (total > HTTP_MAX_BODY_SIZE) { sendError(req, 413, "Request body too large"); return; }
            if (index == 0 && len == total) handleApiMaster(req, data, len);
        }
    );

    // GET /api/schedules
    _server.on("/api/schedules", HTTP_GET, [](AsyncWebServerRequest* req) {
        handleGetSchedules(req);
    });

    // Semua operasi schedule (tambah/edit/hapus/status) kini via /api/schedule-op
    // dengan field action di body JSON — tidak perlu dynamic routing
    // Endpoint ini dipanggil dari JS dengan field "action" di body
    _server.on("/api/schedule-op", HTTP_POST,
        [](AsyncWebServerRequest* req) {},
        nullptr,
        [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index, size_t total) {
            if (total > HTTP_MAX_BODY_SIZE) { sendError(req, 413, "Request body too large"); return; }
            if (index != 0 || len != total) return;
            notifyActivity();
            if (!validateSession(req)) { sendError(req, 401, "Unauthorized"); return; }

            DynamicJsonDocument doc(1024);
            if (deserializeJson(doc, data, len)) { sendError(req, 400, "Invalid JSON"); return; }

            const char* action = doc["action"] | "";

            // action: "add" → tambah jadwal baru
            if (strcmp(action, "add") == 0) {
                auto& schedules = StorageManager::getSchedules();
                if ((int)schedules.size() >= SCHEDULE_MAX_ENTRIES) {
                    sendError(req, 422, "Maximum schedule entries reached"); return;
                }
                ScheduleEntry entry;
                entry.id          = ScheduleManager::generateId();
                entry.status      = ScheduleStatus::ACTIVE;
                entry.startHour   = 0; entry.startMin = 0;
                entry.endHour     = 23; entry.endMin  = 59;
                entry.intervalMin = DEFAULT_INTERVAL_MIN;
                memset(entry.days, 1, sizeof(entry.days));
                String errMsg;
                if (!parseScheduleFields(doc.as<JsonObject>(), entry, errMsg, isValidString)) {
                    sendError(req, 400, errMsg.c_str()); return;
                }
                if (entry.label.isEmpty()) entry.label = ScheduleManager::generateDefaultLabel(entry);
                schedules.push_back(entry);
                if (!StorageManager::saveSchedules()) {
                    schedules.pop_back();
                    sendError(req, 500, "Failed to save schedule"); return;
                }
                StaticJsonDocument<128> resp;
                resp["ok"] = true; resp["id"] = entry.id;
                sendJson(req, 201, resp);
                return;
            }

            // action: "edit" → edit jadwal (butuh field "id")
            if (strcmp(action, "edit") == 0) {
                const char* idStr = doc["id"] | "";
                if (strlen(idStr) == 0) { sendError(req, 400, "id required"); return; }
                auto& schedules = StorageManager::getSchedules();
                ScheduleEntry* target = nullptr;
                for (auto& s : schedules) if (s.id == idStr) { target = &s; break; }
                if (!target) { sendError(req, 404, "Schedule not found"); return; }
                ScheduleEntry backup = *target;
                String errMsg;
                if (!parseScheduleFields(doc.as<JsonObject>(), *target, errMsg, isValidString)) {
                    *target = backup; sendError(req, 400, errMsg.c_str()); return;
                }
                if (!StorageManager::saveSchedules()) {
                    *target = backup; sendError(req, 500, "Failed to save schedule"); return;
                }
                StaticJsonDocument<64> resp; resp["ok"] = true;
                sendJson(req, 200, resp);
                return;
            }

            // action: "delete" → hapus jadwal (butuh field "id")
            if (strcmp(action, "delete") == 0) {
                const char* idStr = doc["id"] | "";
                if (strlen(idStr) == 0) { sendError(req, 400, "id required"); return; }
                auto& schedules = StorageManager::getSchedules();
                for (auto it = schedules.begin(); it != schedules.end(); ++it) {
                    if (it->id == idStr) {
                        schedules.erase(it);
                        if (!StorageManager::saveSchedules()) {
                            sendError(req, 500, "Failed to save after delete"); return;
                        }
                        StaticJsonDocument<64> resp; resp["ok"] = true;
                        sendJson(req, 200, resp);
                        return;
                    }
                }
                sendError(req, 404, "Schedule not found");
                return;
            }

            // action: "set_status" → ubah status (butuh field "id" dan "status")
            if (strcmp(action, "set_status") == 0) {
                const char* idStr = doc["id"] | "";
                if (strlen(idStr) == 0) { sendError(req, 400, "id required"); return; }
                ScheduleStatus newStatus = ScheduleStatus::ACTIVE;
                if (doc["status"].is<const char*>()) {
                    const char* st = doc["status"] | "active";
                    if      (strcmp(st, "skip_once") == 0) newStatus = ScheduleStatus::SKIP_ONCE;
                    else if (strcmp(st, "disabled")  == 0) newStatus = ScheduleStatus::SCHED_DISABLED;
                } else {
                    int v = doc["status"] | 0;
                    if (v >= 0 && v <= 2) newStatus = (ScheduleStatus)v;
                }
                auto& schedules = StorageManager::getSchedules();
                for (auto& s : schedules) {
                    if (s.id == idStr) {
                        s.status = newStatus;
                        if (!StorageManager::saveSchedules()) {
                            sendError(req, 500, "Failed to save schedule"); return;
                        }
                        StaticJsonDocument<64> resp;
                        resp["ok"] = true; resp["status"] = (int)newStatus;
                        sendJson(req, 200, resp);
                        return;
                    }
                }
                sendError(req, 404, "Schedule not found");
                return;
            }

            sendError(req, 400, "Unknown action");
        }
    );

    // GET /api/default-interval
    _server.on("/api/default-interval", HTTP_GET, [](AsyncWebServerRequest* req) {
        handleGetDefaultInterval(req);
    });

    // POST /api/default-interval
    _server.on("/api/default-interval", HTTP_POST,
        [](AsyncWebServerRequest* req) {},
        nullptr,
        [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index, size_t total) {
            if (total > HTTP_MAX_BODY_SIZE) { sendError(req, 413, "Request body too large"); return; }
            if (index == 0 && len == total) handlePostDefaultInterval(req, data, len);
        }
    );

    // GET /api/settings
    _server.on("/api/settings", HTTP_GET, [](AsyncWebServerRequest* req) {
        handleGetSettings(req);
    });

    // POST /api/settings
    _server.on("/api/settings", HTTP_POST,
        [](AsyncWebServerRequest* req) {},
        nullptr,
        [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index, size_t total) {
            if (total > HTTP_MAX_BODY_SIZE) { sendError(req, 413, "Request body too large"); return; }
            if (index == 0 && len == total) handlePostSettings(req, data, len);
        }
    );

    // POST /api/refill-reset
    _server.on("/api/refill-reset", HTTP_POST,
        [](AsyncWebServerRequest* req) {},
        nullptr,
        [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index, size_t total) {
            if (total > HTTP_MAX_BODY_SIZE) { sendError(req, 413, "Request body too large"); return; }
            if (index == 0 && len == total) handleRefillReset(req, data, len);
        }
    );

    // GET /api/activity-log
    _server.on("/api/activity-log", HTTP_GET, [](AsyncWebServerRequest* req) {
        handleGetActivityLog(req);
    });

    // DELETE /api/activity-log
    _server.on("/api/activity-log", HTTP_DELETE, [](AsyncWebServerRequest* req) {
        handleDeleteActivityLog(req);
    });

    // POST /api/wifi-reset
    _server.on("/api/wifi-reset", HTTP_POST, [](AsyncWebServerRequest* req) {
        handleWifiReset(req);
    });

    // POST /api/wifi-connect — simpan credentials dan restart ke STA mode
    _server.on("/api/wifi-connect", HTTP_POST,
        [](AsyncWebServerRequest* req) {},
        nullptr,
        [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index, size_t total) {
            if (total > HTTP_MAX_BODY_SIZE) { sendError(req, 413, "Request body too large"); return; }
            if (index == 0 && len == total) {
                notifyActivity();
                if (!validateSession(req)) { sendError(req, 401, "Unauthorized"); return; }
                StaticJsonDocument<256> doc;
                if (deserializeJson(doc, data, len)) { sendError(req, 400, "Invalid JSON"); return; }
                const char* ssid = doc["ssid"] | "";
                const char* pass = doc["password"] | "";
                if (strlen(ssid) == 0) { sendError(req, 400, "SSID required"); return; }
                if (!StorageManager::saveWifi(String(ssid), String(pass))) {
                    sendError(req, 500, "Failed to save WiFi credentials"); return;
                }
                StaticJsonDocument<64> resp;
                resp["ok"] = true;
                resp["message"] = "WiFi credentials saved. Rebooting to STA mode...";
                sendJson(req, 200, resp);
                delay(300);
                ESP.restart();
            }
        }
    );

    // 404 handler
    _server.onNotFound([](AsyncWebServerRequest* req) {
        AsyncWebServerResponse* res = req->beginResponse(404, "application/json",
            "{\"error\":\"Not found\"}");
        addSecurityHeaders(res);
        req->send(res);
    });

    // Jangan start/listen saat boot sebelum WiFi STA tersedia.
    // WiFiManager akan memanggil ensureNetworkReady() setelah koneksi berhasil.
    _ready = false;
    _serverStarted = false;
    Serial.println("[WebServer] Routes terdaftar; menunggu WiFi STA untuk start HTTP server");
}

// =============================================================================
// Security Helpers
// =============================================================================

bool WebServer::validateSession(AsyncWebServerRequest* req) {
    String token = "";

    // Check Authorization: Bearer <token> header
    if (req->hasHeader("Authorization")) {
        String auth = req->header("Authorization");
        if (auth.startsWith("Bearer ")) {
            token = auth.substring(7);
            token.trim();
        }
    }

    // Fallback: check session_token cookie
    if (token.isEmpty() && req->hasHeader("Cookie")) {
        String cookies = req->header("Cookie");
        int idx = cookies.indexOf("session_token=");
        if (idx >= 0) {
            int start = idx + 14;
            int end   = cookies.indexOf(';', start);
            token = (end >= 0) ? cookies.substring(start, end) : cookies.substring(start);
            token.trim();
        }
    }

    if (token.isEmpty()) return false;

    uint32_t now = millis();
    for (uint8_t i = 0; i < AUTH_MAX_SESSIONS; i++) {
        if (_sessions[i].token == token) {
            // Cek expiry dengan toleransi: session dianggap expired hanya jika
            // now > expiresMs DAN selisihnya wajar (bukan akibat millis() baru reset 0)
            // Saat baru boot, millis() kecil, expiresMs besar → pasti belum expired.
            // Anggap expired jika now > expiresMs dan now > 60 detik (sudah boot penuh).
            bool isExpired = (now > _sessions[i].expiresMs) && (now > 60000UL);
            if (!isExpired) {
                // Extend TTL on every valid request (sliding window)
                _sessions[i].expiresMs = now + AUTH_SESSION_TTL_MS;
                // Simpan ke flash maksimal setiap 5 menit agar tidak terlalu sering write
                static uint32_t _lastSaveMs = 0;
                if (now - _lastSaveMs > 300000UL) {
                    _lastSaveMs = now;
                    saveSessions();
                }
                return true;
            } else {
                // Token expired -- clear it
                _sessions[i].token     = "";
                _sessions[i].expiresMs = 0;
                saveSessions();
                return false;
            }
        }
    }
    return false;
}

String WebServer::createSession() {
    uint32_t now = millis();

    // Find an empty or expired slot
    int slot = -1;
    for (uint8_t i = 0; i < AUTH_MAX_SESSIONS; i++) {
        if (_sessions[i].token.isEmpty() || now >= _sessions[i].expiresMs) {
            slot = i;
            break;
        }
    }

    // If all slots are full, evict slot 0 (oldest)
    if (slot < 0) slot = 0;

    // Generate 64-char hex token using hardware RNG (esp_random)
    char buf[65];
    for (int i = 0; i < 8; i++) {
        uint32_t r = esp_random();
        snprintf(buf + i * 8, 9, "%08x", r);
    }
    buf[64] = '\0';

    _sessions[slot].token     = String(buf);
    _sessions[slot].expiresMs = now + AUTH_SESSION_TTL_MS;

    saveSessions();
    return _sessions[slot].token;
}

void WebServer::invalidateSession(const String& token) {
    for (uint8_t i = 0; i < AUTH_MAX_SESSIONS; i++) {
        if (_sessions[i].token == token) {
            _sessions[i].token     = "";
            _sessions[i].expiresMs = 0;
            saveSessions();
            return;
        }
    }
}

void WebServer::saveSessions() {
    // Simpan session aktif ke LittleFS agar bertahan restart/brownout
    // expiresMs disimpan sebagai offset detik dari waktu sekarang (relative)
    // sehingga saat restart, sisa TTL tetap terjaga
    uint32_t now = millis();
    StaticJsonDocument<512> doc;
    JsonArray arr = doc.to<JsonArray>();

    for (uint8_t i = 0; i < AUTH_MAX_SESSIONS; i++) {
        if (_sessions[i].token.isEmpty()) continue;
        if (now >= _sessions[i].expiresMs) continue;  // sudah expired

        JsonObject obj = arr.createNestedObject();
        obj["token"]      = _sessions[i].token;
        // Simpan remaining TTL dalam milidetik
        obj["remainMs"]   = (uint32_t)(_sessions[i].expiresMs - now);
    }

    File f = LittleFS.open(FILE_SESSIONS ".tmp", "w");
    if (!f) return;
    serializeJson(doc, f);
    f.close();

    if (LittleFS.exists(FILE_SESSIONS)) LittleFS.remove(FILE_SESSIONS);
    LittleFS.rename(FILE_SESSIONS ".tmp", FILE_SESSIONS);
}

void WebServer::loadSessions() {
    if (!LittleFS.exists(FILE_SESSIONS)) return;

    File f = LittleFS.open(FILE_SESSIONS, "r");
    if (!f) return;

    StaticJsonDocument<512> doc;
    DeserializationError err = deserializeJson(doc, f);
    f.close();
    if (err) {
        LittleFS.remove(FILE_SESSIONS);
        return;
    }

    uint32_t now = millis();
    uint8_t  slot = 0;
    JsonArray arr = doc.as<JsonArray>();

    for (JsonObject obj : arr) {
        if (slot >= AUTH_MAX_SESSIONS) break;
        const char* tok     = obj["token"] | "";
        uint32_t    remainMs = obj["remainMs"] | (uint32_t)0;

        if (strlen(tok) == 0 || remainMs == 0) continue;

        // Pasang TTL minimal 5 menit agar token tidak langsung expired setelah boot
        if (remainMs < 300000UL) remainMs = 300000UL;

        _sessions[slot].token     = String(tok);
        _sessions[slot].expiresMs = now + remainMs;
        slot++;
    }

    Serial.printf("[WebServer] %d sesi dimuat dari flash\n", slot);
}

bool WebServer::checkRateLimit(const String& ip) {
    uint32_t now = millis();

    // Hash IP string to a slot index 0-15
    uint32_t hash = 0;
    for (size_t i = 0; i < ip.length(); i++) {
        hash = hash * 31 + (uint8_t)ip[i];
    }
    uint8_t idx = hash % 16;

    RateLimitEntry& entry = _rateLimits[idx];

    // Reset window if it has expired
    if (now - entry.windowStartMs > RATE_LIMIT_WINDOW_MS) {
        entry.failCount     = 0;
        entry.windowStartMs = now;
    }

    return entry.failCount < RATE_LIMIT_MAX_FAILS;
}

void WebServer::recordFailedLogin(const String& ip) {
    uint32_t now = millis();

    uint32_t hash = 0;
    for (size_t i = 0; i < ip.length(); i++) {
        hash = hash * 31 + (uint8_t)ip[i];
    }
    uint8_t idx = hash % 16;

    RateLimitEntry& entry = _rateLimits[idx];

    // Reset window if it has expired
    if (now - entry.windowStartMs > RATE_LIMIT_WINDOW_MS) {
        entry.failCount     = 0;
        entry.windowStartMs = now;
    }

    entry.failCount++;
    Serial.printf("[WebServer] Failed login from %s (count: %d)\n",
                  ip.c_str(), entry.failCount);
}

void WebServer::addSecurityHeaders(AsyncWebServerResponse* res) {
    res->addHeader("X-Content-Type-Options", "nosniff");
    res->addHeader("X-Frame-Options",        "DENY");
    res->addHeader("Cache-Control",          "no-store, no-cache, must-revalidate");
    res->addHeader("Pragma",                 "no-cache");
    // Izinkan semua inline script/style — perangkat embedded lokal
    res->addHeader("Content-Security-Policy",
        "default-src * 'unsafe-inline' 'unsafe-eval' data: blob:;");
}

bool WebServer::isValidString(const String& s, size_t maxLen) {
    if (s.isEmpty() || s.length() > maxLen) return false;
    for (size_t i = 0; i < s.length(); i++) {
        char c = s[i];
        // Allow printable ASCII only (0x20-0x7E)
        if (c < 0x20 || c > 0x7E) return false;
    }
    return true;
}

// =============================================================================
// Public Route Handlers
// =============================================================================

void WebServer::handleRoot(AsyncWebServerRequest* req) {
    notifyActivity();
    // Saat AP mode (provisioning), auto-login langsung ke /app
    if (WiFiManager::getMode() == WIFI_MODE_AP) {
        if (!validateSession(req)) {
            // Buat session otomatis — siapapun yang connect ke hotspot sudah punya akses fisik
            String token = createSession();
            AsyncWebServerResponse* res = req->beginResponse(302);
            res->addHeader("Location", "/app?t=" + token);
            addSecurityHeaders(res);
            req->send(res);
            return;
        }
    }
    if (validateSession(req)) {
        AsyncWebServerResponse* res = req->beginResponse(302);
        res->addHeader("Location", "/app");
        addSecurityHeaders(res);
        req->send(res);
    } else {
        AsyncWebServerResponse* res = req->beginResponse(302);
        res->addHeader("Location", "/login");
        addSecurityHeaders(res);
        req->send(res);
    }
}

void WebServer::handleLogin(AsyncWebServerRequest* req) {
    notifyActivity();
    // Saat AP mode, redirect langsung ke root (yang akan auto-login)
    if (WiFiManager::getMode() == WIFI_MODE_AP) {
        AsyncWebServerResponse* res = req->beginResponse(302);
        res->addHeader("Location", "/");
        addSecurityHeaders(res);
        req->send(res);
        return;
    }
    // Already logged in -- redirect to app
    if (validateSession(req)) {
        AsyncWebServerResponse* res = req->beginResponse(302);
        res->addHeader("Location", "/app");
        addSecurityHeaders(res);
        req->send(res);
        return;
    }
    // Serve login page from PROGMEM
    req->send("text/html", LOGIN_HTML_LEN,
        [](uint8_t* buf, size_t maxLen, size_t offset) -> size_t {
            esp_task_wdt_reset();
            size_t remaining = LOGIN_HTML_LEN - offset;
            size_t toSend = remaining < maxLen ? remaining : maxLen;
            memcpy_P(buf, LOGIN_HTML + offset, toSend);
            return toSend;
        });
}

void WebServer::handleApiLogin(AsyncWebServerRequest* req, uint8_t* data, size_t len) {
    notifyActivity();

    String ip = req->client()->remoteIP().toString();

    // Check rate limit before processing
    if (!checkRateLimit(ip)) {
        sendError(req, 429, "Too many failed attempts. Try again later.");
        return;
    }

    // Parse JSON body
    StaticJsonDocument<256> doc;
    DeserializationError err = deserializeJson(doc, data, len);
    if (err) {
        sendError(req, 400, "Invalid JSON");
        return;
    }

    const char* username = doc["username"] | "";
    const char* password = doc["password"] | "";

    if (strlen(username) == 0 || strlen(password) == 0) {
        recordFailedLogin(ip);
        sendError(req, 400, "Username and password required");
        return;
    }

    // Validate username
    if (strcmp(username, WEBAPP_USERNAME) != 0) {
        recordFailedLogin(ip);
        sendError(req, 401, "Invalid credentials");
        return;
    }

    // Verify password against stored SHA-256 hash
    String storedHash = StorageManager::loadPasswordHash();
    bool   valid      = false;

    if (storedHash.isEmpty()) {
        // No hash stored yet -- compare against config default and persist hash
        String defaultHash = StorageManager::hashPassword(WEBAPP_PASSWORD);
        if (StorageManager::hashPassword(String(password)) == defaultHash) {
            StorageManager::savePasswordHash(defaultHash);
            valid = true;
        }
    } else {
        valid = StorageManager::verifyPassword(String(password), storedHash);
    }

    if (!valid) {
        recordFailedLogin(ip);
        sendError(req, 401, "Invalid credentials");
        return;
    }

    // Login successful -- create session
    String token = createSession();
    gWebAppActive = true;

    StaticJsonDocument<128> resp;
    resp["token"] = token;
    resp["ttl"]   = AUTH_SESSION_TTL_MS / 1000;

    String body;
    serializeJson(resp, body);

    AsyncWebServerResponse* res = req->beginResponse(200, "application/json", body);
    res->addHeader("Set-Cookie",
        "session_token=" + token + "; HttpOnly; SameSite=Strict; Max-Age=3600");
    addSecurityHeaders(res);
    req->send(res);
}

// =============================================================================
// Protected Route Handlers
// =============================================================================

void WebServer::handleApiLogout(AsyncWebServerRequest* req) {
    notifyActivity();

    if (!validateSession(req)) {
        sendError(req, 401, "Unauthorized");
        return;
    }

    // Extract token from header or cookie
    String token = "";
    if (req->hasHeader("Authorization")) {
        String auth = req->header("Authorization");
        if (auth.startsWith("Bearer ")) {
            token = auth.substring(7);
            token.trim();
        }
    }
    if (token.isEmpty() && req->hasHeader("Cookie")) {
        String cookies = req->header("Cookie");
        int idx = cookies.indexOf("session_token=");
        if (idx >= 0) {
            int start = idx + 14;
            int end   = cookies.indexOf(';', start);
            token = (end >= 0) ? cookies.substring(start, end) : cookies.substring(start);
            token.trim();
        }
    }

    if (!token.isEmpty()) {
        invalidateSession(token);
    }

    StaticJsonDocument<64> resp;
    resp["ok"] = true;
    String body;
    serializeJson(resp, body);

    AsyncWebServerResponse* res = req->beginResponse(200, "application/json", body);
    res->addHeader("Set-Cookie",
        "session_token=; HttpOnly; SameSite=Strict; Max-Age=0; "
        "Expires=Thu, 01 Jan 1970 00:00:00 GMT");
    addSecurityHeaders(res);
    req->send(res);
}

void WebServer::handleApiStatus(AsyncWebServerRequest* req) {
    notifyActivity();

    if (!validateSession(req)) {
        sendError(req, 401, "Unauthorized");
        return;
    }

    Settings&   cfg    = StorageManager::getSettings();
    RefillData& refill = StorageManager::getRefill();

    DynamicJsonDocument doc(1024);

    // Time
    doc["time"]["synced"]    = TimeManager::isTimeSynced();
    doc["time"]["ntpSynced"] = TimeManager::isNTPSynced();
    doc["time"]["unix"]      = TimeManager::getUnixTime();

    // Spray
    doc["spray"]["isSpraying"]  = SprayController::isSpraying();
    doc["spray"]["lastSprayTs"] = SprayController::getLastSprayTs();
    doc["spray"]["lastSource"]  = SprayController::getLastSource();
    doc["spray"]["durationMs"]  = cfg.sprayMs;

    // Master switch
    doc["master"] = cfg.master;

    // Battery
    doc["battery"]["percent"]    = BatteryMonitor::getPercent();
    doc["battery"]["voltage"]    = BatteryMonitor::getVoltage();
    doc["battery"]["estHours"]   = BatteryMonitor::getEstHours();
    doc["battery"]["isLow"]      = BatteryMonitor::isLow();
    doc["battery"]["isCritical"] = BatteryMonitor::isCritical();

    // Refill
    doc["refill"]["percent"]        = RefillMonitor::getPercent();
    doc["refill"]["remainingCount"] = RefillMonitor::getRemainingCount();
    doc["refill"]["isLow"]          = RefillMonitor::isLow();
    doc["refill"]["capacityMl"]     = refill.capacityMl;
    doc["refill"]["sprayCount"]     = refill.sprayCount;
    doc["refill"]["maxSprays"]      = refill.maxSprays;

    // WiFi
    doc["wifi"]["connected"] = WiFiManager::isConnected();
    doc["wifi"]["ip"]        = WiFiManager::getLocalIP();
    doc["wifi"]["mode"]      = (WiFiManager::getMode() == WIFI_MODE_STA) ? "sta" : "ap";

    // Power
    doc["power"]["mode"]           = (int)cfg.powerMode;
    doc["power"]["wifiOn"]         = PowerManager::isWifiOn();
    doc["power"]["wifiTimeoutMin"] = cfg.wifiTimeoutMin;

    // Scheduler
    doc["scheduler"]["anyActive"] = ScheduleManager::isAnyScheduleActive();
    const ScheduleEntry* active   = ScheduleManager::getActiveSchedule();
    if (active) {
        doc["scheduler"]["activeLabel"] = active->label;
    } else {
        doc["scheduler"]["activeLabel"] = nullptr;
    }

    // Default interval
    doc["defaultInterval"]["enabled"]     = cfg.diEnabled;
    doc["defaultInterval"]["intervalMin"] = cfg.diIntervalMin;

    // Firmware version
    doc["firmware"] = FIRMWARE_VERSION;

    sendJson(req, 200, doc);
}

void WebServer::handleApiSyncTime(AsyncWebServerRequest* req, uint8_t* data, size_t len) {
    notifyActivity();

    if (!validateSession(req)) {
        sendError(req, 401, "Unauthorized");
        return;
    }

    StaticJsonDocument<128> doc;
    DeserializationError err = deserializeJson(doc, data, len);
    if (err) {
        sendError(req, 400, "Invalid JSON");
        return;
    }

    uint32_t unixTs  = doc["unix"]      | 0;
    int      tzRaw   = doc["tzOffset"]  | (int)NTP_TIMEZONE_DEFAULT;

    if (unixTs == 0) {
        sendError(req, 400, "unix timestamp required");
        return;
    }

    if (tzRaw < -12 || tzRaw > 14) {
        sendError(req, 400, "tzOffset out of range (-12 to 14)");
        return;
    }

    int8_t tzOffset = (int8_t)tzRaw;

    // Selalu simpan tzOffset ke settings terlebih dahulu
    // (syncFromClient mungkin diabaikan jika NTP baru saja sync,
    //  tapi timezone harus tetap tersimpan)
    Settings& cfg = StorageManager::getSettings();
    if (cfg.tzOffset != tzOffset) {
        cfg.tzOffset = tzOffset;
        long tzSec = (long)tzOffset * 3600L;
        configTime(tzSec, 0, NTP_SERVER_1, NTP_SERVER_2);
        StorageManager::saveSettings();
        Serial.printf("[WebServer] Timezone diperbarui ke UTC%+d dan disimpan\n", tzOffset);
    }

    // Sync waktu dari client (akan diabaikan jika NTP baru sync < 60 detik)
    TimeManager::syncFromClient(unixTs, tzOffset);

    StaticJsonDocument<64> resp;
    resp["ok"]   = true;
    resp["unix"] = TimeManager::getUnixTime();
    sendJson(req, 200, resp);
}

void WebServer::handleApiSpray(AsyncWebServerRequest* req) {
    notifyActivity();

    if (!validateSession(req)) {
        sendError(req, 401, "Unauthorized");
        return;
    }

    if (!StorageManager::getSettings().master) {
        sendError(req, 403, "Master switch is off");
        return;
    }

    if (SprayController::isSpraying() || ScheduleManager::isRepeatPending()) {
        sendError(req, 409, "Spray cycle already in progress");
        return;
    }

    // Semua spray wajib memenuhi tiga syarat: WiFi connected + NTP synced + Web ready.
    // Request ini sendiri sudah datang dari Web Server, tetapi NTP tetap diverifikasi.
    if (!ScheduleManager::ensureSprayPrerequisitesBlocking()) {
        sendError(req, 503, "Spray ditahan: WiFi + NTP + mDNS + HTTP Web Server belum READY");
        return;
    }

    bool ok = SprayController::spray("manual");
    if (!ok) {
        sendError(req, 409, "Spray already in progress");
        return;
    }

    // Setup repeat spray jika dikonfigurasi lebih dari 1
    uint8_t repeat = StorageManager::getSettings().sprayRepeat;
    if (repeat > 1) {
        ScheduleManager::triggerRepeat("manual", repeat - 1);
    }

    StaticJsonDocument<64> resp;
    resp["ok"] = true;
    sendJson(req, 200, resp);
}

void WebServer::handleApiMaster(AsyncWebServerRequest* req, uint8_t* data, size_t len) {
    notifyActivity();

    if (!validateSession(req)) {
        sendError(req, 401, "Unauthorized");
        return;
    }

    StaticJsonDocument<64> doc;
    DeserializationError err = deserializeJson(doc, data, len);
    if (err) {
        sendError(req, 400, "Invalid JSON");
        return;
    }

    if (!doc.containsKey("master")) {
        sendError(req, 400, "master field required");
        return;
    }

    bool master = doc["master"].as<bool>();
    StorageManager::getSettings().master = master;

    if (!StorageManager::saveSettings()) {
        sendError(req, 500, "Failed to save settings");
        return;
    }

    StaticJsonDocument<64> resp;
    resp["ok"]     = true;
    resp["master"] = master;
    sendJson(req, 200, resp);
}

// =============================================================================
// Schedule CRUD
// =============================================================================

void WebServer::handleGetSchedules(AsyncWebServerRequest* req) {
    notifyActivity();

    if (!validateSession(req)) {
        sendError(req, 401, "Unauthorized");
        return;
    }

    auto& schedules = StorageManager::getSchedules();
    DynamicJsonDocument doc(2048);
    JsonArray arr = doc.to<JsonArray>();

    for (const auto& s : schedules) {
        JsonObject obj = arr.createNestedObject();
        obj["id"]          = s.id;
        obj["label"]       = s.label;
        obj["startHour"]   = s.startHour;
        obj["startMin"]    = s.startMin;
        obj["endHour"]     = s.endHour;
        obj["endMin"]      = s.endMin;
        obj["intervalMin"] = s.intervalMin;
        obj["status"]      = (int)s.status;
        JsonArray days = obj.createNestedArray("days");
        for (int i = 0; i < 7; i++) days.add(s.days[i]);
    }

    sendJson(req, 200, doc);
}

// Internal helper: parse schedule fields from a JSON object into a ScheduleEntry.
// Returns false and sets errMsg on validation failure.
static bool parseScheduleFields(JsonObject obj, ScheduleEntry& entry,
                                 String& errMsg,
                                 bool (*validStr)(const String&, size_t)) {
    // Label (optional)
    const char* label = obj["label"] | "";
    if (strlen(label) > 0) {
        if (!validStr(String(label), SCHEDULE_LABEL_MAX_LEN)) {
            errMsg = "Invalid label";
            return false;
        }
        entry.label = String(label);
    }

    // Days array (optional, must be exactly 7 elements if present)
    if (obj.containsKey("days")) {
        JsonArray days = obj["days"].as<JsonArray>();
        if (days.size() != 7) {
            errMsg = "days must have 7 elements";
            return false;
        }
        for (int i = 0; i < 7; i++) {
            entry.days[i] = days[i].as<uint8_t>() ? 1 : 0;
        }
    }

    // Time fields
    if (obj.containsKey("startHour")) {
        int v = obj["startHour"].as<int>();
        if (v < 0 || v > 23) { errMsg = "startHour out of range"; return false; }
        entry.startHour = (uint8_t)v;
    }
    if (obj.containsKey("startMin")) {
        int v = obj["startMin"].as<int>();
        if (v < 0 || v > 59) { errMsg = "startMin out of range"; return false; }
        entry.startMin = (uint8_t)v;
    }
    if (obj.containsKey("endHour")) {
        int v = obj["endHour"].as<int>();
        if (v < 0 || v > 23) { errMsg = "endHour out of range"; return false; }
        entry.endHour = (uint8_t)v;
    }
    if (obj.containsKey("endMin")) {
        int v = obj["endMin"].as<int>();
        if (v < 0 || v > 59) { errMsg = "endMin out of range"; return false; }
        entry.endMin = (uint8_t)v;
    }

    // Interval
    if (obj.containsKey("intervalMin")) {
        int v = obj["intervalMin"].as<int>();
        if (v < INTERVAL_MIN_MINUTES || v > INTERVAL_MAX_MINUTES) {
            errMsg = "intervalMin out of range";
            return false;
        }
        entry.intervalMin = (uint16_t)v;
    }

    return true;
}

// =============================================================================
// Default Interval
// =============================================================================

void WebServer::handleGetDefaultInterval(AsyncWebServerRequest* req) {
    notifyActivity();

    if (!validateSession(req)) {
        sendError(req, 401, "Unauthorized");
        return;
    }

    Settings& cfg = StorageManager::getSettings();
    StaticJsonDocument<64> resp;
    resp["enabled"]     = cfg.diEnabled;
    resp["intervalMin"] = cfg.diIntervalMin;
    sendJson(req, 200, resp);
}

void WebServer::handlePostDefaultInterval(AsyncWebServerRequest* req, uint8_t* data, size_t len) {
    notifyActivity();

    if (!validateSession(req)) {
        sendError(req, 401, "Unauthorized");
        return;
    }

    StaticJsonDocument<128> doc;
    DeserializationError err = deserializeJson(doc, data, len);
    if (err) {
        sendError(req, 400, "Invalid JSON");
        return;
    }

    Settings& cfg = StorageManager::getSettings();

    if (doc.containsKey("enabled")) {
        cfg.diEnabled = doc["enabled"].as<bool>();
    }

    if (doc.containsKey("intervalMin")) {
        int v = doc["intervalMin"].as<int>();
        if (v < INTERVAL_MIN_MINUTES || v > INTERVAL_MAX_MINUTES) {
            sendError(req, 400, "intervalMin out of range");
            return;
        }
        cfg.diIntervalMin = (uint16_t)v;
    }

    if (!StorageManager::saveSettings()) {
        sendError(req, 500, "Failed to save settings");
        return;
    }

    StaticJsonDocument<64> resp;
    resp["ok"]          = true;
    resp["enabled"]     = cfg.diEnabled;
    resp["intervalMin"] = cfg.diIntervalMin;
    sendJson(req, 200, resp);
}

// =============================================================================
// Settings
// =============================================================================

void WebServer::handleGetSettings(AsyncWebServerRequest* req) {
    notifyActivity();

    if (!validateSession(req)) {
        sendError(req, 401, "Unauthorized");
        return;
    }

    Settings& cfg = StorageManager::getSettings();
    StaticJsonDocument<256> resp;
    resp["master"]         = cfg.master;
    resp["sprayMs"]        = cfg.sprayMs;
    resp["sprayRepeat"]    = cfg.sprayRepeat;
    resp["powerMode"]      = (int)cfg.powerMode;
    resp["wifiTimeoutMin"] = cfg.wifiTimeoutMin;
    resp["tzOffset"]       = cfg.tzOffset;
    resp["diEnabled"]      = cfg.diEnabled;
    resp["diIntervalMin"]  = cfg.diIntervalMin;
    resp["apSsid"]         = cfg.apSsid;
    resp["apPasswordSet"]  = (cfg.apPassword.length() >= 8);
    sendJson(req, 200, resp);
}

void WebServer::handlePostSettings(AsyncWebServerRequest* req, uint8_t* data, size_t len) {
    notifyActivity();

    if (!validateSession(req)) {
        sendError(req, 401, "Unauthorized");
        return;
    }

    StaticJsonDocument<256> doc;
    DeserializationError err = deserializeJson(doc, data, len);
    if (err) {
        sendError(req, 400, "Invalid JSON");
        return;
    }

    Settings& cfg    = StorageManager::getSettings();
    Settings  backup = cfg;

    if (doc.containsKey("master")) {
        cfg.master = doc["master"].as<bool>();
    }

    if (doc.containsKey("sprayMs")) {
        int v = doc["sprayMs"].as<int>();
        if (v < SPRAY_DURATION_MIN_MS || v > SPRAY_DURATION_MAX_MS) {
            cfg = backup;
            sendError(req, 400, "sprayMs out of range");
            return;
        }
        cfg.sprayMs = (uint16_t)v;
    }

    if (doc.containsKey("sprayRepeat")) {
        int v = doc["sprayRepeat"].as<int>();
        if (v < 1 || v > SPRAY_REPEAT_MAX) {
            cfg = backup;
            sendError(req, 400, "sprayRepeat must be 1–5");
            return;
        }
        cfg.sprayRepeat = (uint8_t)v;
    }

    if (doc.containsKey("powerMode")) {
        int v = doc["powerMode"].as<int>();
        if (v < 0 || v > 2) {
            cfg = backup;
            sendError(req, 400, "powerMode must be 0, 1, or 2");
            return;
        }
        cfg.powerMode = (PowerMode)v;
        PowerManager::setMode(cfg.powerMode);
    }

    if (doc.containsKey("wifiTimeoutMin")) {
        int v = doc["wifiTimeoutMin"].as<int>();
        if (v < POWER_WIFI_TIMEOUT_MIN_MIN || v > POWER_WIFI_TIMEOUT_MAX_MIN) {
            cfg = backup;
            sendError(req, 400, "wifiTimeoutMin out of range");
            return;
        }
        cfg.wifiTimeoutMin = (uint8_t)v;
    }

    if (doc.containsKey("tzOffset")) {
        int v = doc["tzOffset"].as<int>();
        if (v < -12 || v > 14) {
            cfg = backup;
            sendError(req, 400, "tzOffset out of range");
            return;
        }
        cfg.tzOffset = (int8_t)v;
        // Terapkan timezone baru ke sistem waktu langsung
        long tzSec = (long)v * 3600L;
        configTime(tzSec, 0, NTP_SERVER_1, NTP_SERVER_2);
    }

    // Optional password change
    if (doc.containsKey("password")) {
        const char* newPwd = doc["password"] | "";
        if (strlen(newPwd) < 8) {
            cfg = backup;
            sendError(req, 400, "Password must be at least 8 characters");
            return;
        }
        if (!isValidString(String(newPwd), 64)) {
            cfg = backup;
            sendError(req, 400, "Invalid password characters");
            return;
        }
        String hash = StorageManager::hashPassword(String(newPwd));
        if (!StorageManager::savePasswordHash(hash)) {
            cfg = backup;
            sendError(req, 500, "Failed to save password");
            return;
        }
    }

    // Optional AP SSID change
    if (doc.containsKey("apSsid")) {
        const char* newSsid = doc["apSsid"] | "";
        if (strlen(newSsid) < 1 || strlen(newSsid) > 32) {
            cfg = backup;
            sendError(req, 400, "apSsid must be 1-32 characters");
            return;
        }
        if (!isValidString(String(newSsid), 32)) {
            cfg = backup;
            sendError(req, 400, "Invalid apSsid characters");
            return;
        }
        cfg.apSsid = String(newSsid);
    }

    // Optional AP Password change
    if (doc.containsKey("apPassword")) {
        const char* newApPwd = doc["apPassword"] | "";
        // Allow empty (open network) or min 8 chars
        if (strlen(newApPwd) > 0 && strlen(newApPwd) < 8) {
            cfg = backup;
            sendError(req, 400, "apPassword must be empty or at least 8 characters");
            return;
        }
        if (strlen(newApPwd) > 0 && !isValidString(String(newApPwd), 64)) {
            cfg = backup;
            sendError(req, 400, "Invalid apPassword characters");
            return;
        }
        cfg.apPassword = String(newApPwd);
    }

    if (!StorageManager::saveSettings()) {
        cfg = backup;
        sendError(req, 500, "Failed to save settings");
        return;
    }

    StaticJsonDocument<64> resp;
    resp["ok"] = true;
    sendJson(req, 200, resp);
}

// =============================================================================
// Refill Reset
// =============================================================================

void WebServer::handleRefillReset(AsyncWebServerRequest* req, uint8_t* data, size_t len) {
    notifyActivity();

    if (!validateSession(req)) {
        sendError(req, 401, "Unauthorized");
        return;
    }

    StaticJsonDocument<64> doc;
    DeserializationError err = deserializeJson(doc, data, len);
    if (err) {
        sendError(req, 400, "Invalid JSON");
        return;
    }

    int capacityMl = doc["capacityMl"] | doc["capacity_ml"] | (int)REFILL_ML_LARGE;
    if (capacityMl != REFILL_ML_LARGE && capacityMl != REFILL_ML_SMALL) {
        sendError(req, 400, "capacityMl must be 225 or 160");
        return;
    }

    RefillMonitor::reset(capacityMl);

    if (!StorageManager::saveRefill()) {
        sendError(req, 500, "Failed to save refill data");
        return;
    }

    StaticJsonDocument<128> resp;
    resp["ok"]             = true;
    resp["capacityMl"]     = capacityMl;
    resp["percent"]        = RefillMonitor::getPercent();
    resp["remainingCount"] = RefillMonitor::getRemainingCount();
    sendJson(req, 200, resp);
}

// =============================================================================
// Activity Log
// =============================================================================

void WebServer::handleGetActivityLog(AsyncWebServerRequest* req) {
    notifyActivity();

    if (!validateSession(req)) {
        sendError(req, 401, "Unauthorized");
        return;
    }

    ActivityLog& log = StorageManager::getActivityLog();

    // Determine how many entries to return (up to ACTIVITY_LOG_DISPLAY)
    uint16_t count      = (log.count < ACTIVITY_LOG_DISPLAY) ? log.count : ACTIVITY_LOG_DISPLAY;
    uint8_t  maxEntries = ACTIVITY_LOG_MAX_ENTRIES;

    DynamicJsonDocument doc(2048);
    doc["total"] = log.count;
    JsonArray arr = doc.createNestedArray("entries");

    // Iterate from newest to oldest using the circular buffer head pointer
    for (uint16_t i = 0; i < count; i++) {
        int idx = ((int)log.head - 1 - (int)i + maxEntries * 2) % maxEntries;
        JsonObject obj = arr.createNestedObject();
        obj["ts"]  = log.entries[idx].ts;
        obj["src"] = log.entries[idx].src;
    }

    sendJson(req, 200, doc);
}

void WebServer::handleDeleteActivityLog(AsyncWebServerRequest* req) {
    notifyActivity();

    if (!validateSession(req)) {
        sendError(req, 401, "Unauthorized");
        return;
    }

    if (!StorageManager::clearActivityLog()) {
        sendError(req, 500, "Failed to clear activity log");
        return;
    }

    StaticJsonDocument<64> resp;
    resp["ok"] = true;
    sendJson(req, 200, resp);
}

// =============================================================================
// WiFi Reset
// =============================================================================

void WebServer::handleWifiReset(AsyncWebServerRequest* req) {
    notifyActivity();

    if (!validateSession(req)) {
        sendError(req, 401, "Unauthorized");
        return;
    }

    StaticJsonDocument<128> resp;
    resp["ok"]      = true;
    resp["message"] = "WiFi credentials cleared. Rebooting to provisioning mode...";
    sendJson(req, 200, resp);

    // Clear credentials and reboot
    delay(300);
    WiFiManager::resetCredentials();
}

// =============================================================================
// Helper Methods
// =============================================================================

void WebServer::sendJson(AsyncWebServerRequest* req, int code, const JsonDocument& doc) {
    String body;
    serializeJson(doc, body);
    AsyncWebServerResponse* res = req->beginResponse(code, "application/json", body);
    addSecurityHeaders(res);
    req->send(res);
}

void WebServer::sendError(AsyncWebServerRequest* req, int code, const char* msg) {
    StaticJsonDocument<128> doc;
    doc["error"] = msg;
    String body;
    serializeJson(doc, body);
    AsyncWebServerResponse* res = req->beginResponse(code, "application/json", body);
    addSecurityHeaders(res);
    req->send(res);
}

bool WebServer::ensureServerStarted() {
    if (_serverStarted) return true;

    _server.begin();
    _serverStarted = true;
    Serial.println("[WebServer] HTTP server started/listening pada port 80");
    esp_task_wdt_reset();
    yield();
    return true;
}

bool WebServer::ensureNetworkReady() {
    // HARD WEB GATE:
    // 1) WiFi STA benar-benar connected
    // 2) DHCP/local IP valid
    // 3) mDNS responder aktif
    // 4) AsyncWebServer sudah begin/listen pada port 80
    // 5) network settle selesai
    //
    // PENTING: tidak ada self-HTTP health probe di sini. ESP32 tidak perlu
    // membuka koneksi TCP/HTTP ke IP miliknya sendiri untuk membuktikan bahwa
    // AsyncWebServer siap. Probe tersebut dapat gagal walaupun browser dari
    // perangkat lain sudah berhasil membuka Web App, dan dapat menimbulkan
    // konflik AsyncTCP/LwIP.
    if (!WiFiManager::isConnected()) {
        resetNetworkReady();
        return false;
    }

    IPAddress ip = WiFi.localIP();
    if (ip == IPAddress(0, 0, 0, 0)) {
        resetNetworkReady();
        return false;
    }

    if (!WiFiManager::ensureMDNSReady()) {
        Serial.println("[WebServer] mDNS belum READY");
        resetNetworkReady();
        return false;
    }

    if (!ensureServerStarted()) {
        resetNetworkReady();
        return false;
    }

    // Jika state internal masih valid, tidak perlu mengulang settle.
    if (_ready && isReady()) {
        return true;
    }

    Serial.printf("[WebServer] Menunggu network settle %lu ms...\n",
                  WEB_READY_SETTLE_MS);
    watchdogSafeDelay(WEB_READY_SETTLE_MS);

    // Setelah settle, state berikut adalah bukti readiness internal.
    // Tidak ada koneksi TCP/HTTP tambahan dari ESP32 ke dirinya sendiri.
    if (!WiFiManager::isConnected() ||
        WiFi.localIP() == IPAddress(0, 0, 0, 0) ||
        !WiFiManager::ensureMDNSReady() ||
        !_serverStarted) {
        Serial.println("[WebServer] WEB HARD READY gagal — state jaringan berubah saat settle");
        resetNetworkReady();
        return false;
    }

    _ready = true;
    _networkReadySinceMs = millis();
    _lastHealthCheckMs = _networkReadySinceMs; // dipertahankan untuk kompatibilitas state lama
    Serial.printf("[WebServer] WEB HARD READY — IP %s:80 + mDNS + HTTP server listening\n",
                  WiFi.localIP().toString().c_str());
    return true;
}

bool WebServer::verifyReadyNow() {
    // FINAL CHECK — dipanggil tepat sebelum motor ON.
    // Ini hanya memeriksa state internal yang tidak melakukan koneksi TCP/HTTP
    // ke diri sendiri. Untuk request manual dari Web App, request yang sedang
    // diproses sudah menjadi bukti bahwa HTTP server dapat diakses.
    if (!WiFiManager::isConnected()) {
        Serial.println("[WebServer] FINAL WEB CHECK GAGAL — WiFi belum connected");
        resetNetworkReady();
        return false;
    }

    IPAddress ip = WiFi.localIP();
    if (ip == IPAddress(0, 0, 0, 0)) {
        Serial.println("[WebServer] FINAL WEB CHECK GAGAL — IP STA belum valid");
        resetNetworkReady();
        return false;
    }

    if (!WiFiManager::ensureMDNSReady() || !ensureServerStarted()) {
        Serial.println("[WebServer] FINAL WEB CHECK GAGAL — mDNS/HTTP belum ready");
        resetNetworkReady();
        return false;
    }

    _ready = true;
    _networkReadySinceMs = millis();
    _lastHealthCheckMs = _networkReadySinceMs;
    Serial.printf("[WebServer] FINAL WEB CHECK LULUS — HTTP server listening pada %s:80\n",
                  ip.toString().c_str());
    return true;
}

void WebServer::resetNetworkReady() {
    _ready = false;
    _lastHealthCheckMs = 0;
    _networkReadySinceMs = 0;
}

void WebServer::notifyActivity() {
    gWebAppActive = true;
    PowerManager::onWebActivity();
}

bool WebServer::isReady() {
    // Readiness ditentukan oleh state internal server + interface STA.
    // Tidak bergantung pada hasil self-HTTP probe dan tidak kedaluwarsa setelah
    // beberapa detik selama koneksi WiFi yang sama masih aktif.
    return _ready &&
           _serverStarted &&
           WiFiManager::isConnected() &&
           WiFiManager::isMDNSReady() &&
           (WiFi.localIP() != IPAddress(0, 0, 0, 0));
}
