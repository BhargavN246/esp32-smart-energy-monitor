#pragma once

#include <cstdint>

namespace energy {

enum class PowerState : std::uint8_t {
    ActiveMonitoring = 0,
    IdleDeepSleep = 1,
    OtaWindow = 2,
    LowBatterySleep = 3,
};

enum class WakeReason : std::uint8_t {
    PowerOn = 0,
    RtcTimer = 1,
    Ext0LoadInterrupt = 2,
    SoftwareReset = 3,
};

struct PowerConfig {
    float idle_current_threshold_a = 0.15f;
    std::uint32_t idle_samples_before_sleep = 3U;
    std::uint32_t active_interval_sec = 5U;
    std::uint32_t idle_sleep_interval_sec = 30U;
    std::uint32_t low_battery_sleep_sec = 120U;
    float low_battery_volts = 3.35f;
    float publish_current_delta_a = 0.05f;
    float publish_power_delta_w = 10.0f;
    std::uint32_t force_heartbeat_cycles = 6U;
    std::uint32_t ota_check_interval_cycles = 12U;
};

struct PowerDecision {
    PowerState next_state = PowerState::ActiveMonitoring;
    std::uint32_t sleep_duration_sec = 5U;
    bool enable_ext0_wake = false;
    bool should_publish = true;
    bool should_check_ota = false;
};

// Persisted in RTC slow memory across ESP32 deep-sleep cycles.
struct RtcSessionState {
    std::uint32_t wake_count = 0U;
    std::uint32_t consecutive_idle_samples = 0U;
    std::uint32_t cycles_since_publish = 0U;
    std::uint32_t cycles_since_ota_check = 0U;
    float last_published_current_a = 0.0f;
    float last_published_power_w = 0.0f;
    float cumulative_energy_wh = 0.0f;
    std::uint8_t in_idle_sleep = 0U;
};

// Duty-cycle current estimator for host simulation and telemetry reporting.
struct DutyCycleProfile {
    float sleep_current_ma = 0.015f;        // ESP32 deep sleep + RTC + comparator quiescent
    float analog_front_end_ma = 0.080f;     // Bias divider + op-amp/comparator quiescent
    float measure_current_ma = 42.0f;       // Active CPU @ 80 MHz (Wi-Fi off) during ADC burst
    float measure_duration_s = 0.25f;
    float wifi_tx_current_ma = 145.0f;      // Average during Wi-Fi connect + TLS MQTT publish
    float wifi_tx_duration_s = 2.20f;
    float cycle_period_s = 30.0f;
    float publish_probability = 0.20f;      // Delta-gated publish fraction during idle load
};

class PowerManager {
public:
    explicit PowerManager(PowerConfig cfg = PowerConfig{});

    // Evaluates the latest measurement and wake cause, updating `rtc` state
    // and returning sleep duration, EXT0 wake configuration, and radio gating.
    PowerDecision evaluate(WakeReason wake_reason,
                           float i_rms_a,
                           float active_power_w,
                           float battery_volts,
                           RtcSessionState& rtc) const;

    static float estimate_average_current_ma(const DutyCycleProfile& profile);
    static float estimate_battery_hours(float battery_capacity_mah, float avg_current_ma);
    static float battery_soc_percent(float battery_volts,
                                     float empty_volts = 3.20f,
                                     float full_volts = 4.20f);
    static const char* state_name(PowerState state);

private:
    PowerConfig cfg_;
};

}  // namespace energy
