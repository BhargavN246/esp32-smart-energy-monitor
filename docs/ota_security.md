# Secure Over-The-Air (OTA) Firmware Updates

## 1. Dual-Partition Flash Layout (`partitions.csv`)

The 4 MB ESP32 flash is partitioned into two equal `1.5 MB` OTA application slots (`app0` and `app1`) plus `otadata` for atomic boot selection and rollback:

| Partition | Type / SubType | Offset | Size | Purpose |
| --- | --- | --- | --- | --- |
| `nvs` | `data / nvs` | `0x9000` | `20 KB` | Calibration & Wi-Fi state |
| `otadata` | `data / ota` | `0xE000` | `8 KB` | Active boot slot selector & state |
| `app0` | `app / ota_0` | `0x10000` | `1.5 MB` | OTA Slot A |
| `app1` | `app / ota_1` | `0x190000` | `1.5 MB` | OTA Slot B |
| `spiffs` | `data / spiffs` | `0x310000` | `896 KB` | Optional local logs / cert bundle |
| `coredump` | `data / coredump` | `0x3F0000` | `64 KB` | Post-mortem crash capture |

---

## 2. Verification & Rollback Flow

```mermaid
sequenceDiagram
    participant ESP as ESP32 Node
    participant SRV as HTTPS OTA Server
    participant BL as ESP32 Bootloader
    ESP->>SRV: GET /ota/manifest.json (TLS CA verified)
    SRV-->>ESP: version, version_code, url, sha256, size
    ESP->>ESP: Enforce HTTPS, slot bounds & anti-rollback
    ESP->>SRV: GET /ota/fw-x.y.z.bin (TLS)
    SRV-->>ESP: Stream binary chunks
    ESP->>ESP: Hash with hardware mbedTLS SHA-256 while writing inactive slot
    ESP->>ESP: Constant-time digest comparison
    alt Digest matches
        ESP->>BL: Update.end(true) & ESP.restart()
        BL->>ESP: Boot new slot (PENDING_VERIFY)
        ESP->>ESP: Complete ADC sampling & sanity checks
        ESP->>BL: esp_ota_mark_app_valid_cancel_rollback()
    else Digest or size mismatch
        ESP->>ESP: Update.abort() (keep current slot untouched)
    end
```

---

## 3. Manifest Format

```json
{
  "version": "1.3.0",
  "version_code": 10300,
  "url": "https://192.168.1.10:8443/ota/fw-1.3.0.bin",
  "sha256": "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",
  "size": 842112,
  "mandatory": false
}
```

## 4. Security Controls Implemented

- **TLS Root CA verification:** `WiFiClientSecure::setCACert()` validates both the MQTT broker (`8883`) and HTTPS OTA endpoint (`8443`).
- **Plaintext transport blocked by default:** `http://` URLs return `OtaVerifyResult::InsecureTransport` unless explicitly enabled for local lab testing.
- **Anti-rollback version enforcement:** Manifests with `version_code < current_version_code` are rejected with `OtaVerifyResult::RollbackRejected`.
- **Integrity checking:** Firmware binaries are hashed with SHA-256 (self-contained FIPS 180-4 in `src/core/ota_security.cpp` for host testing, hardware-accelerated `mbedtls_sha256` on ESP32) and compared in constant time.
- **Automatic rollback safety:** Newly booted slots call `esp_ota_mark_app_valid_cancel_rollback()` only after booting and completing initial ADC sampling.
