# =============================================================================
# generate_secrets.ps1 — Generate secrets.h dari file .env untuk Arduino IDE
# =============================================================================
# Penggunaan:
#   powershell -ExecutionPolicy Bypass -File .\generate_secrets.ps1
# =============================================================================

$ErrorActionPreference = "Stop"

$scriptDir   = Split-Path -Parent $MyInvocation.MyCommand.Path
$envPath     = Join-Path $scriptDir ".env"
$secretsPath = Join-Path $scriptDir "secrets.h"

if (-not (Test-Path $envPath)) {
    Write-Error "File .env tidak ditemukan di '$envPath'. Salin .env.example menjadi .env terlebih dahulu."
    exit 1
}

$values = @{}
foreach ($rawLine in Get-Content $envPath -Encoding UTF8) {
    $line = $rawLine.Trim()
    if ([string]::IsNullOrWhiteSpace($line) -or $line.StartsWith("#")) {
        continue
    }

    $eqIdx = $line.IndexOf("=")
    if ($eqIdx -lt 1) {
        continue
    }

    $key = $line.Substring(0, $eqIdx).Trim()
    $val = $line.Substring($eqIdx + 1).Trim()

    # Hilangkan kutip pembungkus jika ada
    if (($val.StartsWith('"') -and $val.EndsWith('"') -and $val.Length -ge 2) -or
        ($val.StartsWith("'") -and $val.EndsWith("'") -and $val.Length -ge 2)) {
        $val = $val.Substring(1, $val.Length - 2)
    }

    $values[$key] = $val
}

$requiredKeys = @("WEBAPP_USERNAME", "WEBAPP_PASSWORD", "AP_SSID", "AP_PASSWORD")
foreach ($k in $requiredKeys) {
    if (-not $values.ContainsKey($k) -or [string]::IsNullOrEmpty($values[$k])) {
        Write-Error "Key wajib '$k' tidak ditemukan atau kosong di .env."
        exit 1
    }
}

if ($values["WEBAPP_PASSWORD"].Length -lt 8) {
    Write-Warning "WEBAPP_PASSWORD kurang dari 8 karakter."
}
if ($values["AP_PASSWORD"].Length -lt 8) {
    Write-Warning "AP_PASSWORD kurang dari 8 karakter (WiFi.softAP akan dianggap open network jika < 8)."
}

function Escape-CString([string]$s) {
    return $s.Replace('\', '\\').Replace('"', '\"')
}

$username = Escape-CString $values["WEBAPP_USERNAME"]
$webPass  = Escape-CString $values["WEBAPP_PASSWORD"]
$apSsid   = Escape-CString $values["AP_SSID"]
$apPass   = Escape-CString $values["AP_PASSWORD"]

$content = @"
#pragma once

// =============================================================================
// secrets.h — Kredensial Sensitif Smart Matic Spray (JANGAN DI-COMMIT KE GIT!)
// =============================================================================
// File ini diabaikan oleh .gitignore dan dibaca langsung oleh config.h saat
// compile di Arduino IDE.
// Dihasilkan dari .env oleh generate_secrets.ps1.
// =============================================================================

// Kredensial Web App
#define WEBAPP_USERNAME     "$username"
#define WEBAPP_PASSWORD     "$webPass"

// Kredensial Hotspot Provisioning
#define AP_SSID             "$apSsid"
#define AP_PASSWORD         "$apPass"
"@

[System.IO.File]::WriteAllText($secretsPath, $content + "`r`n", [System.Text.UTF8Encoding]::new($false))
Write-Host "OK: secrets.h berhasil diperbarui dari .env" -ForegroundColor Green
