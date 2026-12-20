#include "drivers/mqtt_client.hpp"

#ifndef HOST_TEST
#include <Arduino.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

namespace drivers {

MqttTelemetryClient::MqttTelemetryClient(const MqttConfig& cfg) : cfg_(cfg) {}

bool MqttTelemetryClient::connect_wifi() {
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(true);
    WiFi.begin(cfg_.wifi_ssid, cfg_.wifi_password);

    const std::uint32_t start_ms = millis();
    while (WiFi.status() != WL_CONNECTED &&
           (millis() - start_ms) < cfg_.wifi_timeout_ms) {
        delay(50);
    }
    return WiFi.status() == WL_CONNECTED;
}

void MqttTelemetryClient::disconnect_wifi() {
    WiFi.disconnect(true, false);
    WiFi.mode(WIFI_OFF);
}

std::int32_t MqttTelemetryClient::rssi_dbm() const {
    return (WiFi.status() == WL_CONNECTED) ? static_cast<std::int32_t>(WiFi.RSSI()) : -127;
}

bool MqttTelemetryClient::publish_telemetry(const energy::TelemetryFrame& frame) {
    if (WiFi.status() != WL_CONNECTED) {
        return false;
    }

    char payload[320];
    char status_online[96];
    char status_lwt[96];

    const std::size_t payload_len =
        energy::encode_telemetry_json(frame, payload, sizeof(payload));
    const std::size_t online_len =
        energy::encode_status_json(cfg_.device_id, cfg_.firmware_version, true, status_online, sizeof(status_online));
    const std::size_t lwt_len =
        energy::encode_status_json(cfg_.device_id, cfg_.firmware_version, false, status_lwt, sizeof(status_lwt));

    if (payload_len == 0U || online_len == 0U || lwt_len == 0U) {
        return false;
    }

    WiFiClient plain_client;
    WiFiClientSecure tls_client;
    Client* net_client = &plain_client;

    if (cfg_.use_tls) {
        if (cfg_.root_ca_pem != nullptr) {
            tls_client.setCACert(cfg_.root_ca_pem);
        }
        net_client = &tls_client;
    }

    PubSubClient mqtt(*net_client);
    mqtt.setServer(cfg_.broker_host, cfg_.broker_port);
    mqtt.setBufferSize(512);
    mqtt.setSocketTimeout(static_cast<uint16_t>((cfg_.mqtt_timeout_ms + 999U) / 1000U));

    const bool connected = mqtt.connect(
        cfg_.device_id,
        cfg_.username,
        cfg_.password,
        cfg_.status_topic,
        0,
        true,
        status_lwt);

    if (!connected) {
        return false;
    }

    mqtt.publish(cfg_.status_topic, status_online, true);
    const bool ok = mqtt.publish(cfg_.telemetry_topic, payload, false);
    mqtt.loop();
    delay(20);
    mqtt.disconnect();
    return ok;
}

}  // namespace drivers
#endif  // HOST_TEST
