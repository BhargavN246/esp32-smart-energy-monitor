#pragma once

#include "core/ota_security.hpp"

#include <cstdint>

namespace drivers {

struct OtaConfig {
    const char* manifest_url = "";
    const char* root_ca_pem = nullptr;
    std::uint32_t current_version_code = 10200U;
    bool allow_insecure_dev = false;
};

// Pull-based HTTPS OTA updater with streaming SHA-256 verification and
// ESP-IDF dual-partition rollback marking.
class OtaUpdater {
public:
    explicit OtaUpdater(const OtaConfig& cfg);

    // Call early after boot to confirm the newly booted OTA slot is healthy.
    void mark_current_app_valid() const;

    // Fetches manifest over TLS, enforces anti-rollback & HTTPS, streams image
    // into inactive OTA partition, verifies SHA-256 digest, and reboots if OK.
    energy::OtaVerifyResult check_and_update() const;

private:
    OtaConfig cfg_;
};

}  // namespace drivers
