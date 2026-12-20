#include "core/ota_security.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace energy {

namespace {

constexpr std::uint32_t kSha256K[64] = {
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
    0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
    0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
    0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
    0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
    0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
    0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
    0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U,
};

inline std::uint32_t rotr(std::uint32_t x, std::uint32_t n) {
    return (x >> n) | (x << (32U - n));
}

bool extract_json_string(const std::string& json, const char* key, std::string& out) {
    const std::string needle = std::string("\"") + key + "\"";
    std::size_t pos = json.find(needle);
    if (pos == std::string::npos) {
        return false;
    }
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) {
        return false;
    }
    pos = json.find('"', pos + 1U);
    if (pos == std::string::npos) {
        return false;
    }
    const std::size_t start = pos + 1U;
    const std::size_t end = json.find('"', start);
    if (end == std::string::npos) {
        return false;
    }
    out = json.substr(start, end - start);
    return true;
}

bool extract_json_uint(const std::string& json, const char* key, std::uint32_t& out) {
    const std::string needle = std::string("\"") + key + "\"";
    std::size_t pos = json.find(needle);
    if (pos == std::string::npos) {
        return false;
    }
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) {
        return false;
    }
    ++pos;
    while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) {
        ++pos;
    }
    if (pos >= json.size() || !std::isdigit(static_cast<unsigned char>(json[pos]))) {
        return false;
    }
    char* end_ptr = nullptr;
    const unsigned long val = std::strtoul(json.c_str() + pos, &end_ptr, 10);
    if (end_ptr == json.c_str() + pos) {
        return false;
    }
    out = static_cast<std::uint32_t>(val);
    return true;
}

bool extract_json_bool(const std::string& json, const char* key, bool& out) {
    const std::string needle = std::string("\"") + key + "\"";
    std::size_t pos = json.find(needle);
    if (pos == std::string::npos) {
        return false;
    }
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) {
        return false;
    }
    ++pos;
    while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) {
        ++pos;
    }
    if (json.compare(pos, 4U, "true") == 0) {
        out = true;
        return true;
    }
    if (json.compare(pos, 5U, "false") == 0) {
        out = false;
        return true;
    }
    return false;
}

bool is_valid_sha256_hex(const std::string& s) {
    if (s.size() != 64U) {
        return false;
    }
    for (char ch : s) {
        if (!std::isxdigit(static_cast<unsigned char>(ch))) {
            return false;
        }
    }
    return true;
}

}  // namespace

Sha256::Sha256() {
    reset();
}

void Sha256::reset() {
    state_[0] = 0x6a09e667U;
    state_[1] = 0xbb67ae85U;
    state_[2] = 0x3c6ef372U;
    state_[3] = 0xa54ff53aU;
    state_[4] = 0x510e527fU;
    state_[5] = 0x9b05688cU;
    state_[6] = 0x1f83d9abU;
    state_[7] = 0x5be0cd19U;
    bit_count_ = 0U;
    buffer_len_ = 0U;
}

void Sha256::compress_block(const std::uint8_t block[kBlockBytes]) {
    std::uint32_t w[64];
    for (std::size_t i = 0U; i < 16U; ++i) {
        w[i] = (static_cast<std::uint32_t>(block[i * 4U]) << 24U) |
               (static_cast<std::uint32_t>(block[i * 4U + 1U]) << 16U) |
               (static_cast<std::uint32_t>(block[i * 4U + 2U]) << 8U) |
               (static_cast<std::uint32_t>(block[i * 4U + 3U]));
    }
    for (std::size_t i = 16U; i < 64U; ++i) {
        const std::uint32_t s0 = rotr(w[i - 15U], 7U) ^ rotr(w[i - 15U], 18U) ^ (w[i - 15U] >> 3U);
        const std::uint32_t s1 = rotr(w[i - 2U], 17U) ^ rotr(w[i - 2U], 19U) ^ (w[i - 2U] >> 10U);
        w[i] = w[i - 16U] + s0 + w[i - 7U] + s1;
    }

    std::uint32_t a = state_[0];
    std::uint32_t b = state_[1];
    std::uint32_t c = state_[2];
    std::uint32_t d = state_[3];
    std::uint32_t e = state_[4];
    std::uint32_t f = state_[5];
    std::uint32_t g = state_[6];
    std::uint32_t h = state_[7];

    for (std::size_t i = 0U; i < 64U; ++i) {
        const std::uint32_t S1 = rotr(e, 6U) ^ rotr(e, 11U) ^ rotr(e, 25U);
        const std::uint32_t ch = (e & f) ^ ((~e) & g);
        const std::uint32_t temp1 = h + S1 + ch + kSha256K[i] + w[i];
        const std::uint32_t S0 = rotr(a, 2U) ^ rotr(a, 13U) ^ rotr(a, 22U);
        const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        const std::uint32_t temp2 = S0 + maj;

        h = g;
        g = f;
        f = e;
        e = d + temp1;
        d = c;
        c = b;
        b = a;
        a = temp1 + temp2;
    }

    state_[0] += a;
    state_[1] += b;
    state_[2] += c;
    state_[3] += d;
    state_[4] += e;
    state_[5] += f;
    state_[6] += g;
    state_[7] += h;
}

void Sha256::update(const std::uint8_t* data, std::size_t len) {
    if (data == nullptr || len == 0U) {
        return;
    }
    bit_count_ += static_cast<std::uint64_t>(len) * 8U;

    std::size_t offset = 0U;
    if (buffer_len_ > 0U) {
        const std::size_t take = std::min(kBlockBytes - buffer_len_, len);
        std::memcpy(buffer_ + buffer_len_, data, take);
        buffer_len_ += take;
        offset += take;
        if (buffer_len_ == kBlockBytes) {
            compress_block(buffer_);
            buffer_len_ = 0U;
        }
    }

    while (offset + kBlockBytes <= len) {
        compress_block(data + offset);
        offset += kBlockBytes;
    }

    if (offset < len) {
        buffer_len_ = len - offset;
        std::memcpy(buffer_, data + offset, buffer_len_);
    }
}

std::array<std::uint8_t, Sha256::kDigestBytes> Sha256::finalize() {
    buffer_[buffer_len_++] = 0x80U;
    if (buffer_len_ > 56U) {
        std::memset(buffer_ + buffer_len_, 0, kBlockBytes - buffer_len_);
        compress_block(buffer_);
        buffer_len_ = 0U;
    }
    std::memset(buffer_ + buffer_len_, 0, 56U - buffer_len_);

    for (std::size_t i = 0U; i < 8U; ++i) {
        buffer_[56U + i] = static_cast<std::uint8_t>(bit_count_ >> (56U - i * 8U));
    }
    compress_block(buffer_);

    std::array<std::uint8_t, kDigestBytes> digest{};
    for (std::size_t i = 0U; i < 8U; ++i) {
        digest[i * 4U] = static_cast<std::uint8_t>(state_[i] >> 24U);
        digest[i * 4U + 1U] = static_cast<std::uint8_t>(state_[i] >> 16U);
        digest[i * 4U + 2U] = static_cast<std::uint8_t>(state_[i] >> 8U);
        digest[i * 4U + 3U] = static_cast<std::uint8_t>(state_[i]);
    }
    return digest;
}

std::string Sha256::hash_hex(const std::uint8_t* data, std::size_t len) {
    Sha256 hasher;
    hasher.update(data, len);
    const auto digest = hasher.finalize();

    char hex[kDigestBytes * 2U + 1U];
    for (std::size_t i = 0U; i < kDigestBytes; ++i) {
        std::snprintf(hex + (i * 2U), 3U, "%02x", digest[i]);
    }
    hex[kDigestBytes * 2U] = '\0';
    return std::string(hex);
}

bool Sha256::constant_time_hex_equal(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) {
        return false;
    }
    unsigned char diff = 0U;
    for (std::size_t i = 0U; i < a.size(); ++i) {
        const auto ca = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(a[i])));
        const auto cb = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(b[i])));
        diff |= static_cast<unsigned char>(ca ^ cb);
    }
    return diff == 0U;
}

OtaManifest parse_ota_manifest(const std::string& json) {
    OtaManifest m{};
    const bool has_ver = extract_json_string(json, "version", m.version);
    const bool has_code = extract_json_uint(json, "version_code", m.version_code);
    const bool has_url = extract_json_string(json, "url", m.url);
    const bool has_sha = extract_json_string(json, "sha256", m.sha256_hex);
    const bool has_size = extract_json_uint(json, "size", m.image_size_bytes);
    (void)extract_json_bool(json, "mandatory", m.mandatory);

    m.valid = has_ver && has_code && has_url && has_sha && has_size;
    return m;
}

OtaVerifyResult validate_ota_manifest(const OtaManifest& manifest,
                                      std::uint32_t current_version_code,
                                      std::uint32_t max_slot_bytes,
                                      bool allow_insecure_http) {
    if (!manifest.valid || manifest.version.empty() || !is_valid_sha256_hex(manifest.sha256_hex)) {
        return OtaVerifyResult::InvalidManifest;
    }

    const bool is_https = manifest.url.rfind("https://", 0U) == 0U;
    const bool is_http = manifest.url.rfind("http://", 0U) == 0U;
    if (!is_https && !(allow_insecure_http && is_http)) {
        return OtaVerifyResult::InsecureTransport;
    }

    if (manifest.image_size_bytes == 0U || manifest.image_size_bytes > max_slot_bytes) {
        return OtaVerifyResult::SizeMismatch;
    }

    if (manifest.version_code < current_version_code) {
        return OtaVerifyResult::RollbackRejected;
    }

    if (manifest.version_code == current_version_code) {
        return OtaVerifyResult::UpToDate;
    }

    return OtaVerifyResult::Ok;
}

OtaVerifyResult verify_firmware_image(const std::uint8_t* image_bytes,
                                      std::size_t image_len,
                                      const OtaManifest& manifest) {
    if (!manifest.valid || !is_valid_sha256_hex(manifest.sha256_hex)) {
        return OtaVerifyResult::InvalidManifest;
    }
    if (image_bytes == nullptr || image_len != manifest.image_size_bytes) {
        return OtaVerifyResult::SizeMismatch;
    }
    const std::string computed = Sha256::hash_hex(image_bytes, image_len);
    if (!Sha256::constant_time_hex_equal(computed, manifest.sha256_hex)) {
        return OtaVerifyResult::DigestMismatch;
    }
    return OtaVerifyResult::Ok;
}

const char* ota_verify_result_name(OtaVerifyResult result) {
    switch (result) {
        case OtaVerifyResult::Ok:
            return "OK";
        case OtaVerifyResult::InvalidManifest:
            return "INVALID_MANIFEST";
        case OtaVerifyResult::InsecureTransport:
            return "INSECURE_TRANSPORT";
        case OtaVerifyResult::RollbackRejected:
            return "ROLLBACK_REJECTED";
        case OtaVerifyResult::UpToDate:
            return "UP_TO_DATE";
        case OtaVerifyResult::SizeMismatch:
            return "SIZE_MISMATCH";
        case OtaVerifyResult::DigestMismatch:
            return "DIGEST_MISMATCH";
        default:
            return "UNKNOWN";
    }
}

}  // namespace energy
