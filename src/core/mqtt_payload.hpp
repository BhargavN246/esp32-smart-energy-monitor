#pragma once

#include "core/energy_meter.hpp"
#include "core/power_manager.hpp"

#include <cstddef>
#include <cstdint>

namespace energy {

struct TelemetryFrame {
    const char* device_id = "esp32-energy-01";
    const char* firmware_version = "1.2.0";
    std::uint32_t sequence = 0U;
    std::uint32_t uptime_sec = 0U;
    Measurement measurement{};
    float battery_volts = 0.0f;
    float battery_pct = 0.0f;
    PowerState state = PowerState::ActiveMonitoring;
    WakeReason wake_reason = WakeReason::PowerOn;
    std::int32_t rssi_dbm = 0;
};

// Encodes a compact, deterministic JSON payload suitable for low-bandwidth MQTT.
// Returns the number of bytes written (excluding null terminator), or 0 on overflow.
std::size_t encode_telemetry_json(const TelemetryFrame& frame,
                                  char* out_buf,
                                  std::size_t buf_size);

// Encodes a minimal JSON online/offline status message for MQTT LWT / birth topics.
std::size_t encode_status_json(const char* device_id,
                               const char* firmware_version,
                               bool online,
                               char* out_buf,
                               std::size_t buf_size);

const char* wake_reason_name(WakeReason reason);

}  // namespace energy
