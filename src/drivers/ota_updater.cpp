#include "drivers/ota_updater.hpp"

#ifndef HOST_TEST
#include <Arduino.h>
#include <HTTPClient.h>
#include <Update.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_ota_ops.h>
#include <mbedtls/sha256.h>

#include <array>
#include <cstdio>
#include <string>

namespace drivers {

namespace {

std::string bytes_to_hex(const std::array<std::uint8_t, 32>& digest) {
    char hex[65];
    for (std::size_t i = 0U; i < digest.size(); ++i) {
        std::snprintf(hex + (i * 2U), 3U, "%02x", digest[i]);
    }
    hex[64] = '\0';
    return std::string(hex);
}

}  // namespace

OtaUpdater::OtaUpdater(const OtaConfig& cfg) : cfg_(cfg) {}

void OtaUpdater::mark_current_app_valid() const {
    const esp_partition_t* running = esp_ota_get_running_partition();
    esp_ota_img_states_t ota_state = ESP_OTA_IMG_UNDEFINED;
    if (running != nullptr &&
        esp_ota_get_state_partition(running, &ota_state) == ESP_OK &&
        ota_state == ESP_OTA_IMG_PENDING_VERIFY) {
        esp_ota_mark_app_valid_cancel_rollback();
    }
}

energy::OtaVerifyResult OtaUpdater::check_and_update() const {
    if (WiFi.status() != WL_CONNECTED) {
        return energy::OtaVerifyResult::InvalidManifest;
    }

    WiFiClientSecure tls_client;
    if (cfg_.root_ca_pem != nullptr) {
        tls_client.setCACert(cfg_.root_ca_pem);
    } else if (cfg_.allow_insecure_dev) {
        tls_client.setInsecure();
    }

    HTTPClient http;
    if (!http.begin(tls_client, cfg_.manifest_url)) {
        return energy::OtaVerifyResult::InsecureTransport;
    }

    const int status = http.GET();
    if (status != HTTP_CODE_OK) {
        http.end();
        return energy::OtaVerifyResult::InvalidManifest;
    }

    const std::string body = http.getString().c_str();
    http.end();

    const energy::OtaManifest manifest = energy::parse_ota_manifest(body);
    const energy::OtaVerifyResult manifest_status = energy::validate_ota_manifest(
        manifest,
        cfg_.current_version_code,
        0x180000U,
        cfg_.allow_insecure_dev);

    if (manifest_status != energy::OtaVerifyResult::Ok) {
        return manifest_status;
    }

    if (!http.begin(tls_client, manifest.url.c_str())) {
        return energy::OtaVerifyResult::InsecureTransport;
    }

    const int bin_status = http.GET();
    if (bin_status != HTTP_CODE_OK) {
        http.end();
        return energy::OtaVerifyResult::SizeMismatch;
    }

    const int content_len = http.getSize();
    if (content_len > 0 && static_cast<std::uint32_t>(content_len) != manifest.image_size_bytes) {
        http.end();
        return energy::OtaVerifyResult::SizeMismatch;
    }

    if (!Update.begin(manifest.image_size_bytes, U_FLASH)) {
        http.end();
        return energy::OtaVerifyResult::SizeMismatch;
    }

    mbedtls_sha256_context sha_ctx;
    mbedtls_sha256_init(&sha_ctx);
    mbedtls_sha256_starts(&sha_ctx, 0);

    WiFiClient* stream = http.getStreamPtr();
    std::uint8_t buf[1024];
    std::size_t total_written = 0U;

    while (http.connected() && total_written < manifest.image_size_bytes) {
        const std::size_t avail = stream->available();
        if (avail == 0U) {
            delay(5);
            continue;
        }
        const std::size_t to_read = (avail < sizeof(buf)) ? avail : sizeof(buf);
        const int n = stream->readBytes(buf, to_read);
        if (n <= 0) {
            break;
        }
        mbedtls_sha256_update(&sha_ctx, buf, static_cast<std::size_t>(n));
        if (Update.write(buf, static_cast<std::size_t>(n)) != static_cast<std::size_t>(n)) {
            mbedtls_sha256_free(&sha_ctx);
            Update.abort();
            http.end();
            return energy::OtaVerifyResult::SizeMismatch;
        }
        total_written += static_cast<std::size_t>(n);
    }

    std::array<std::uint8_t, 32> digest{};
    mbedtls_sha256_finish(&sha_ctx, digest.data());
    mbedtls_sha256_free(&sha_ctx);
    http.end();

    if (total_written != manifest.image_size_bytes) {
        Update.abort();
        return energy::OtaVerifyResult::SizeMismatch;
    }

    const std::string computed_hex = bytes_to_hex(digest);
    if (!energy::Sha256::constant_time_hex_equal(computed_hex, manifest.sha256_hex)) {
        Update.abort();
        return energy::OtaVerifyResult::DigestMismatch;
    }

    if (!Update.end(true)) {
        return energy::OtaVerifyResult::DigestMismatch;
    }

    Serial.printf("[OTA] Verified v%s (%u bytes). Rebooting...\n",
                  manifest.version.c_str(),
                  static_cast<unsigned>(manifest.image_size_bytes));
    Serial.flush();
    delay(100);
    ESP.restart();
    return energy::OtaVerifyResult::Ok;
}

}  // namespace drivers
#endif  // HOST_TEST
