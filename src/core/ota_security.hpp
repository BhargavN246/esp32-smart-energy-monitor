#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace energy {

// Self-contained FIPS 180-4 SHA-256 implementation for host-testable OTA
// integrity verification. On ESP32, hardware-accelerated mbedTLS may be used
// directly in the updater driver to stream large flash images.
class Sha256 {
public:
    static constexpr std::size_t kDigestBytes = 32U;
    static constexpr std::size_t kBlockBytes = 64U;

    Sha256();

    void reset();
    void update(const std::uint8_t* data, std::size_t len);
    std::array<std::uint8_t, kDigestBytes> finalize();

    static std::string hash_hex(const std::uint8_t* data, std::size_t len);
    static bool constant_time_hex_equal(const std::string& a, const std::string& b);

private:
    void compress_block(const std::uint8_t block[kBlockBytes]);

    std::uint32_t state_[8];
    std::uint64_t bit_count_ = 0U;
    std::uint8_t buffer_[kBlockBytes];
    std::size_t buffer_len_ = 0U;
};

struct OtaManifest {
    std::string version;
    std::uint32_t version_code = 0U;
    std::string url;
    std::string sha256_hex;
    std::uint32_t image_size_bytes = 0U;
    bool mandatory = false;
    bool valid = false;
};

enum class OtaVerifyResult : std::uint8_t {
    Ok = 0,
    InvalidManifest = 1,
    InsecureTransport = 2,
    RollbackRejected = 3,
    UpToDate = 4,
    SizeMismatch = 5,
    DigestMismatch = 6,
};

// Parses a flat JSON OTA manifest containing:
// version, version_code, url, sha256, size, optional mandatory.
OtaManifest parse_ota_manifest(const std::string& json);

// Enforces HTTPS-only OTA transport (unless explicitly allowed for dev),
// monotonic version anti-rollback, valid 64-hex SHA-256, and sane image bounds.
OtaVerifyResult validate_ota_manifest(const OtaManifest& manifest,
                                      std::uint32_t current_version_code,
                                      std::uint32_t max_slot_bytes = 0x180000U,
                                      bool allow_insecure_http = false);

// Verifies downloaded image size and SHA-256 digest in constant time.
OtaVerifyResult verify_firmware_image(const std::uint8_t* image_bytes,
                                      std::size_t image_len,
                                      const OtaManifest& manifest);

const char* ota_verify_result_name(OtaVerifyResult result);

}  // namespace energy
