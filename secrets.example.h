#pragma once

// =============================================================================
// secrets.example.h — Template Kredensial Smart Matic Spray (AMAN di-commit)
// =============================================================================
// Cara pakai:
//   - Cara 1 (via .env): Salin .env.example menjadi .env, isi nilainya, lalu
//     jalankan generate_secrets.ps1 untuk membuat secrets.h otomatis.
//   - Cara 2 (manual): Salin file ini menjadi secrets.h, lalu ganti nilainya.
// =============================================================================

// Kredensial Web App
#define WEBAPP_USERNAME     "admin"
#define WEBAPP_PASSWORD     "GANTI_PASSWORD_WEBAPP_MIN_8_KARAKTER"

// Kredensial Hotspot Provisioning
#define AP_SSID             "SmartSpray-Setup"
#define AP_PASSWORD         "GANTI_PASSWORD_AP_MIN_8_KARAKTER"
