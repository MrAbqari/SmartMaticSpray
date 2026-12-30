#pragma once

// =============================================================================
// config.h — Konfigurasi Hardware & Parameter Sistem Smart Matic Spray
// =============================================================================
// ⚠️  PERINGATAN KEAMANAN:
//     Kredensial sensitif (WEBAPP_USERNAME, WEBAPP_PASSWORD, AP_SSID,
//     AP_PASSWORD) dipisahkan ke file .env / secrets.h agar tidak ikut
//     ter-upload ke GitHub.
//     Salin .env.example -> .env lalu jalankan generate_secrets.ps1
//     (atau salin secrets.example.h -> secrets.h) sebelum compile/flash!
// =============================================================================

// -----------------------------------------------------------------------------
// Pin GPIO
// -----------------------------------------------------------------------------
#define PIN_MOSFET      3   // Gate MOSFET (motor DC pewangi) — GPIO3
#define PIN_LED_R       4  // LED RGB — channel Red   (tidak terpasang)
#define PIN_LED_G       2   // LED RGB — channel Green (tidak terpasang)
#define PIN_LED_B       5   // LED RGB — channel Blue  (tidak terpasang)
#define PIN_ADC_BATT    1   // ADC input voltage divider baterai
#define PIN_BUTTON      6   // Push button (INPUT_PULLUP, active LOW)

// -----------------------------------------------------------------------------
// Tipe LED RGB
// Pilih salah satu: COMMON_CATHODE atau COMMON_ANODE
// Common Cathode: HIGH = nyala, LOW = mati
// Common Anode  : LOW  = nyala, HIGH = mati
// -----------------------------------------------------------------------------
#define LED_TYPE_COMMON_CATHODE   // Ganti ke LED_TYPE_COMMON_ANODE jika perlu

#ifdef LED_TYPE_COMMON_CATHODE
  #define LED_ON  HIGH
  #define LED_OFF LOW
#else
  #define LED_ON  LOW
  #define LED_OFF HIGH
#endif

// -----------------------------------------------------------------------------
// Kredensial Web App & Hotspot Provisioning (dari secrets.h / .env)
// -----------------------------------------------------------------------------
#if __has_include("secrets.h")
  #include "secrets.h"
#else
  #error "File secrets.h tidak ditemukan! Salin .env.example ke .env lalu jalankan generate_secrets.ps1, atau salin secrets.example.h ke secrets.h."
#endif

#ifndef WEBAPP_USERNAME
  #error "WEBAPP_USERNAME belum didefinisikan di secrets.h"
#endif
#ifndef WEBAPP_PASSWORD
  #error "WEBAPP_PASSWORD belum didefinisikan di secrets.h"
#endif
#ifndef AP_SSID
  #error "AP_SSID belum didefinisikan di secrets.h"
#endif
#ifndef AP_PASSWORD
  #error "AP_PASSWORD belum didefinisikan di secrets.h"
#endif

// -----------------------------------------------------------------------------
// Konfigurasi NTP
// -----------------------------------------------------------------------------
#define NTP_SERVER_1        "pool.ntp.org"
#define NTP_SERVER_2        "time.nist.gov"
#define NTP_TIMEZONE_DEFAULT  7                    // UTC+7 (WIB)
#define NTP_SYNC_INTERVAL_MS  3600000UL            // Re-sync NTP setiap 1 jam
#define NTP_MAX_RETRIES       3
#define TIME_SAVE_INTERVAL_MS 60000UL              // Simpan unix timestamp ke flash setiap 1 menit

// -----------------------------------------------------------------------------
// Parameter Baterai
// Konfigurasi: 2× 14500 Li-ion 3.7V (SERI) = 7.4V nominal, 8.4V penuh, 6.0V cutoff
// Voltage divider: R1=100kΩ, R2=56kΩ → faktor = (100+56)/56 = 2.786
// V_adc saat penuh = 8.4V / 2.786 = 3.01V (aman, di bawah 3.3V ADC ref)
//
// Skema proteksi overdischarge:
//   Aktual 20% (6.48V) → ditampilkan sebagai 0% di web → master auto-OFF
//   Ini memberi buffer 20% untuk mencegah overdischarge baterai Li-ion
// -----------------------------------------------------------------------------
#define BATT_V_FULL         8.4f    // Tegangan penuh (100% aktual)
#define BATT_V_EMPTY        6.0f    // Tegangan cutoff Li-ion (0% aktual)
#define BATT_V_DISPLAY_ZERO 6.48f   // 20% aktual → ditampilkan 0% dan master OFF
                                    // = 6.0 + 0.20 × (8.4 - 6.0) = 6.48V
#define BATT_VD_FACTOR      2.786f  // Voltage divider: (R1+R2)/R2 = 156/56
#define BATT_ADC_REF        3.3f    // Tegangan referensi ADC ESP32-C3
#define BATT_ADC_MAX        4095    // Resolusi ADC 12-bit
#define BATT_LOW_THRESHOLD  20      // Persen tampilan — tampilkan warning (= ~40% aktual)
#define BATT_CRITICAL_PCT   5       // Persen tampilan — paksa master OFF
#define BATT_UPDATE_MS      30000UL // Update setiap 30 detik (lebih sering untuk proteksi)
#define BATT_ADC_SAMPLES    16      // Jumlah sample untuk averaging
#define BATT_CAPACITY_MAH   500.0f  // Kapasitas total: 2× 500mAh seri = 500mAh efektif

// -----------------------------------------------------------------------------
// Parameter Refill
// Asumsi: ~0.12ml per semprot
// -----------------------------------------------------------------------------
#define REFILL_ML_LARGE     225     // Kapasitas refill besar (ml)
#define REFILL_ML_SMALL     160     // Kapasitas refill kecil (ml)
#define REFILL_ML_PER_SPRAY 0.12f   // Volume per semprot (ml)
#define REFILL_LOW_THRESHOLD 15     // Persen — tampilkan warning

// -----------------------------------------------------------------------------
// Parameter Spray
// Durasi disesuaikan dengan siklus mekanis pewangi (motor butuh ~0.8–1 detik
// untuk menyelesaikan 1 siklus semprot penuh dan kembali ke posisi awal)
// -----------------------------------------------------------------------------
#define SPRAY_DURATION_DEFAULT_MS 1000   // Durasi default (ms) — 1 siklus penuh
#define SPRAY_DURATION_MIN_MS       50   // Minimum valid (ms)
#define SPRAY_DURATION_MAX_MS     5000   // Maksimum valid (ms)
#define SPRAY_REPEAT_DEFAULT        1    // Jumlah semprot per siklus default
#define SPRAY_REPEAT_MAX            5    // Maksimum semprot per siklus
#define SPRAY_REPEAT_DELAY_MS    8000UL  // Jeda antar semprot: 8 detik (fix)

// -----------------------------------------------------------------------------
// Parameter Schedule & Default Interval
// -----------------------------------------------------------------------------
#define SCHEDULE_MAX_ENTRIES    10      // Maksimum jadwal tersimpan
#define SCHEDULE_LABEL_MAX_LEN  32      // Panjang label maksimum (karakter)
#define INTERVAL_MIN_MINUTES    1       // Minimum interval (menit)
#define INTERVAL_MAX_MINUTES    1440    // Maksimum interval (menit = 24 jam)
#define DEFAULT_INTERVAL_MIN    30      // Default interval fallback (menit)

// -----------------------------------------------------------------------------
// Parameter WiFi & Koneksi
// -----------------------------------------------------------------------------
#define WIFI_MAX_RETRIES        8       // Maksimum percobaan connect dalam 1 sesi koneksi
#define WIFI_RETRY_INTERVAL_MS  1800000UL // Dipertahankan untuk kompatibilitas konfigurasi
#define WIFI_CONNECT_TIMEOUT_MS 15000UL // Timeout per percobaan connect (15 detik)
#define WIFI_SCHEDULE_PROVISIONING_AFTER_FAILURES 3 // Gagal 3 sesi persiapan berturut-turut → Provisioning/Hotspot
#define SCHEDULE_WIFI_RETRY_COOLDOWN_MS 30000UL // Jeda antar sesi koneksi scheduler setelah 1 sesi gagal
#define PROVISIONING_TIMEOUT_MS 600000UL // Timeout provisioning mode (10 menit)
#define WEB_READY_SETTLE_MS           1000UL // Stabilisasi jaringan sebelum probe HTTP
#define WEB_READY_HEALTH_PROBE_ATTEMPTS 3   // Harus lolos 3 probe HTTP berurutan
#define WEB_READY_HEALTH_PROBE_DELAY_MS 200UL // Jeda antar probe HTTP sukses
#define WEB_READY_HEALTH_PROBE_TIMEOUT_MS 1500UL // Timeout satu probe HTTP
#define WEB_READY_VALID_MS             5000UL // Umur maksimum hasil probe yang dianggap valid

// -----------------------------------------------------------------------------
// Parameter Keamanan
// -----------------------------------------------------------------------------
#define AUTH_MAX_SESSIONS       5       // Maksimum sesi aktif bersamaan
#define AUTH_SESSION_TTL_MS     3600000UL // TTL session token (1 jam)
#define RATE_LIMIT_MAX_FAILS    5       // Percobaan login gagal sebelum blokir
#define RATE_LIMIT_WINDOW_MS    300000UL  // Window rate limit (5 menit)
#define HTTP_MAX_BODY_SIZE      2048    // Maksimum ukuran request body (bytes)

// -----------------------------------------------------------------------------
// Parameter Power Management
// -----------------------------------------------------------------------------
#define POWER_WIFI_TIMEOUT_DEFAULT_MIN  5   // Default WiFi Auto-Off (menit)
#define POWER_WIFI_TIMEOUT_MIN_MIN      1   // Minimum timeout (menit)
#define POWER_WIFI_TIMEOUT_MAX_MIN      60  // Maksimum timeout (menit)
#define POWER_WAKEUP_BEFORE_SPRAY_MS    180000UL // Mulai persiapan WiFi 3 menit sebelum jadwal

// -----------------------------------------------------------------------------
// Parameter Activity Log
// -----------------------------------------------------------------------------
#define ACTIVITY_LOG_MAX_ENTRIES  50    // Kapasitas circular buffer
#define ACTIVITY_LOG_DISPLAY      20    // Jumlah entri yang ditampilkan di UI

// -----------------------------------------------------------------------------
// Parameter Button
// -----------------------------------------------------------------------------
#define BUTTON_DEBOUNCE_MS      50      // Debounce time (ms)
#define BUTTON_LONG_PRESS_MS    5000    // Durasi long press untuk reset WiFi (ms)

// -----------------------------------------------------------------------------
// Parameter Watchdog
// -----------------------------------------------------------------------------
#define WDT_TIMEOUT_SEC         60      // Watchdog timeout (detik)

// -----------------------------------------------------------------------------
// Parameter CPU
// -----------------------------------------------------------------------------
#define CPU_FREQ_MHZ            80      // Frekuensi CPU (MHz)

// -----------------------------------------------------------------------------
// Path File LittleFS
// -----------------------------------------------------------------------------
#define FILE_SETTINGS       "/settings.json"
#define FILE_WIFI           "/wifi.json"
#define FILE_SCHEDULES      "/schedules.json"
#define FILE_REFILL         "/refill.json"
#define FILE_ACTIVITY_LOG   "/activity_log.json"
#define FILE_SESSIONS       "/sessions.json"
#define FILE_TIME_LAST      "/time_last.json"
#define FILE_SCHEDULE_GUARD "/schedule_guard.json"
#define FILE_TMP_SUFFIX     ".tmp"

// -----------------------------------------------------------------------------
// Parameter Scheduler Recovery / Grace Period
// -----------------------------------------------------------------------------
#define SCHEDULE_PREPARE_BEFORE_MS       180000UL // Mulai persiapan maksimal 3 menit sebelum jadwal
#define SCHEDULE_GRACE_PERIOD_MS          300000UL // Jadwal masih boleh dikompensasi sampai 5 menit setelah slot

// -----------------------------------------------------------------------------
// Versi Firmware
// -----------------------------------------------------------------------------
#define FIRMWARE_VERSION    "2.5.1"
