#pragma once

#include "core/mqtt_payload.hpp"

#include <cstdint>

namespace drivers {

struct MqttConfig {
    const char* wifi_ssid = "";
    const char* wifi_password = "";
    const char* broker_host = "";
    std::uint16_t broker_port = 8883U;
    bool use_tls = true;
    const char* root_ca_pem = nullptr;
    const char* username = nullptr;
    const char* password = nullptr;
    const char* device_id = "esp32-energy-01";
    const char* firmware_version = "1.2.0";
    const char* telemetry_topic = "";
    const char* status_topic = "";
    std::uint32_t wifi_timeout_ms = 10000U;
    std::uint32_t mqtt_timeout_ms = 5000U;
};

// Short-lived Wi-Fi + MQTT client designed for deep-sleep telemetry bursts.
class MqttTelemetryClient {
public:
    explicit MqttTelemetryClient(const MqttConfig& cfg);

    bool connect_wifi();
    void disconnect_wifi();
    std::int32_t rssi_dbm() const;

    bool publish_telemetry(const energy::TelemetryFrame& frame);

private:
    MqttConfig cfg_;
};

}  // namespace drivers
