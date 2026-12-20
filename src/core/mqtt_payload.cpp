#include "core/mqtt_payload.hpp"

#include <cstdio>

namespace energy {

const char* wake_reason_name(WakeReason reason) {
    switch (reason) {
        case WakeReason::PowerOn:
            return "POWER_ON";
        case WakeReason::RtcTimer:
            return "RTC_TIMER";
        case WakeReason::Ext0LoadInterrupt:
            return "EXT0_LOAD";
        case WakeReason::SoftwareReset:
            return "SW_RESET";
        default:
            return "UNKNOWN";
    }
}

std::size_t encode_telemetry_json(const TelemetryFrame& frame,
                                  char* out_buf,
                                  std::size_t buf_size) {
    if (out_buf == nullptr || buf_size == 0U ||
        frame.device_id == nullptr || frame.firmware_version == nullptr) {
        return 0U;
    }

    const int written = std::snprintf(
        out_buf,
        buf_size,
        "{\"id\":\"%s\",\"fw\":\"%s\",\"seq\":%u,\"up\":%u,"
        "\"v\":%.2f,\"i\":%.3f,\"p\":%.2f,\"s\":%.2f,\"q\":%.2f,"
        "\"pf\":%.3f,\"wh\":%.3f,\"vb\":%.2f,\"soc\":%.1f,"
        "\"st\":\"%s\",\"wk\":\"%s\",\"rssi\":%d}",
        frame.device_id,
        frame.firmware_version,
        static_cast<unsigned>(frame.sequence),
        static_cast<unsigned>(frame.uptime_sec),
        static_cast<double>(frame.measurement.v_rms),
        static_cast<double>(frame.measurement.i_rms),
        static_cast<double>(frame.measurement.active_power_w),
        static_cast<double>(frame.measurement.apparent_power_va),
        static_cast<double>(frame.measurement.reactive_power_var),
        static_cast<double>(frame.measurement.power_factor),
        static_cast<double>(frame.measurement.energy_wh),
        static_cast<double>(frame.battery_volts),
        static_cast<double>(frame.battery_pct),
        PowerManager::state_name(frame.state),
        wake_reason_name(frame.wake_reason),
        static_cast<int>(frame.rssi_dbm));

    if (written < 0 || static_cast<std::size_t>(written) >= buf_size) {
        out_buf[0] = '\0';
        return 0U;
    }
    return static_cast<std::size_t>(written);
}

std::size_t encode_status_json(const char* device_id,
                               const char* firmware_version,
                               bool online,
                               char* out_buf,
                               std::size_t buf_size) {
    if (out_buf == nullptr || buf_size == 0U ||
        device_id == nullptr || firmware_version == nullptr) {
        return 0U;
    }

    const int written = std::snprintf(
        out_buf,
        buf_size,
        "{\"id\":\"%s\",\"fw\":\"%s\",\"online\":%s}",
        device_id,
        firmware_version,
        online ? "true" : "false");

    if (written < 0 || static_cast<std::size_t>(written) >= buf_size) {
        out_buf[0] = '\0';
        return 0U;
    }
    return static_cast<std::size_t>(written);
}

}  // namespace energy
