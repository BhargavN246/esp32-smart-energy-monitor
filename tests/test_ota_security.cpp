#include "core/ota_security.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

void expect_true(const char* label, bool cond) {
    if (!cond) {
        std::fprintf(stderr, "FAIL [%s]\n", label);
        std::exit(1);
    }
}

void test_sha256_nist_vectors() {
    const std::string empty_hash = energy::Sha256::hash_hex(nullptr, 0U);
    expect_true("sha256 empty",
                empty_hash == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");

    const char* msg = "abc";
    const std::string abc_hash = energy::Sha256::hash_hex(
        reinterpret_cast<const std::uint8_t*>(msg), std::strlen(msg));
    expect_true("sha256 abc",
                abc_hash == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

    expect_true("const time case insensitive equal",
                energy::Sha256::constant_time_hex_equal(
                    "BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD",
                    abc_hash));
}

void test_manifest_and_anti_rollback() {
    const char* image = "ESP32_FIRMWARE_IMAGE_PAYLOAD_V130";
    const std::size_t image_len = std::strlen(image);
    const std::string digest = energy::Sha256::hash_hex(
        reinterpret_cast<const std::uint8_t*>(image), image_len);

    const std::string json =
        std::string("{\"version\":\"1.3.0\",\"version_code\":10300,") +
        "\"url\":\"https://192.168.1.10:8443/ota/fw-1.3.0.bin\"," +
        "\"sha256\":\"" + digest + "\"," +
        "\"size\":" + std::to_string(image_len) + "," +
        "\"mandatory\":true}";

    const energy::OtaManifest m = energy::parse_ota_manifest(json);
    expect_true("manifest parsed", m.valid);
    expect_true("manifest mandatory", m.mandatory);
    expect_true("upgrade accepted",
                energy::validate_ota_manifest(m, 10200U) == energy::OtaVerifyResult::Ok);
    expect_true("same version up-to-date",
                energy::validate_ota_manifest(m, 10300U) == energy::OtaVerifyResult::UpToDate);
    expect_true("rollback rejected",
                energy::validate_ota_manifest(m, 10400U) == energy::OtaVerifyResult::RollbackRejected);

    expect_true("valid image passes digest",
                energy::verify_firmware_image(
                    reinterpret_cast<const std::uint8_t*>(image), image_len, m) ==
                    energy::OtaVerifyResult::Ok);

    const char* tampered = "ESP32_FIRMWARE_IMAGE_PAYLOAD_V999";
    expect_true("tampered image rejected",
                energy::verify_firmware_image(
                    reinterpret_cast<const std::uint8_t*>(tampered), image_len, m) ==
                    energy::OtaVerifyResult::DigestMismatch);

    energy::OtaManifest http_manifest = m;
    http_manifest.url = "http://192.168.1.10/ota/fw-1.3.0.bin";
    expect_true("http rejected by default",
                energy::validate_ota_manifest(http_manifest, 10200U) ==
                    energy::OtaVerifyResult::InsecureTransport);
    expect_true("http allowed in explicit dev mode",
                energy::validate_ota_manifest(http_manifest, 10200U, 0x180000U, true) ==
                    energy::OtaVerifyResult::Ok);
}

}  // namespace

int main() {
    test_sha256_nist_vectors();
    test_manifest_and_anti_rollback();
    std::puts("PASS: test_ota_security");
    return 0;
}
