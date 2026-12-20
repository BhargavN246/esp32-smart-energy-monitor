#pragma once

// Copy this file to include/secrets.h and fill in your local environment values.
// include/secrets.h is listed in .gitignore so real credentials are never committed.

#define WIFI_SSID "YOUR_WIFI_SSID"
#define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"

// Local Mosquitto broker settings
#define MQTT_BROKER_HOST "192.168.1.10"
#define MQTT_BROKER_PORT 8883
#define MQTT_USE_TLS 1
#define MQTT_USERNAME "energy_node"
#define MQTT_PASSWORD "CHANGE_ME_STRONG_PASSWORD"

// HTTPS OTA manifest endpoint (hosted on local server or GitHub Releases mirror)
#define OTA_MANIFEST_URL "https://192.168.1.10:8443/ota/manifest.json"
#define OTA_ALLOW_INSECURE_DEV 0

// PEM-encoded Root CA certificate validating both MQTT TLS and HTTPS OTA endpoints
static const char* kRootCaCertPem = R"EOF(
-----BEGIN CERTIFICATE-----
REPLACE_WITH_YOUR_ROOT_CA_CERTIFICATE
-----END CERTIFICATE-----
)EOF";
