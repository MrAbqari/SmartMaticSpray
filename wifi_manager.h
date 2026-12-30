#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include "config.h"

// =============================================================================
// WiFiManager — Konektivitas & Provisioning
// =============================================================================

enum class WiFiState {
    BOOT,
    PROVISIONING,
    CONNECTING,
    NORMAL,
    ERROR
};

class WiFiManager {
public:
    // Inisialisasi WiFi — pilih mode otomatis berdasarkan credentials
    static void init();

    // Mulai Provisioning Mode (AP)
    static void startProvisioning();

    // Mulai STA Mode (connect ke WiFi rumah) secara BLOCKING.
    // Fungsi kembali hanya setelah terhubung atau seluruh percobaan gagal.
    static void startSTA();

    // Koneksi khusus scheduler: blocking, hingga WIFI_MAX_RETRIES kali,
    // TANPA langsung masuk Provisioning kecuali sudah gagal berulang kali
    // sebanyak WIFI_SCHEDULE_PROVISIONING_AFTER_FAILURES sesi.
    static bool startSTAForSchedule();

    // Cek koneksi / reconnect. Setelah koneksi terputus, koneksi dicoba secara blocking.
    static void checkReconnect(uint32_t now);

    // Reset credentials dan restart ke Provisioning
    static void resetCredentials();

    // Status koneksi
    static bool isConnected();
    static WiFiState getState();
    static String getLocalIP();
    static WiFiMode_t getMode();
    static bool isMDNSReady();
    static bool ensureMDNSReady();

private:
    static WiFiState _state;
    static uint8_t   _retryCount;
    static uint8_t   _scheduleFailureCount;
    static uint32_t  _lastRetryMs;
    static uint32_t  _provisioningStartMs;
    static uint32_t  _connectStartMs;       // Waktu mulai percobaan connect saat ini
    static bool       _mdnsReady;

    // Koneksi internal dengan pilihan apakah boleh langsung masuk Provisioning.
    static bool connectSavedWiFi(bool allowProvisioning);
};
