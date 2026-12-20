#include "core/power_manager.hpp"

#include <algorithm>
#include <cmath>

namespace energy {

PowerManager::PowerManager(PowerConfig cfg) : cfg_(cfg) {}

PowerDecision PowerManager::evaluate(WakeReason wake_reason,
                                     float i_rms_a,
                                     float active_power_w,
                                     float battery_volts,
                                     RtcSessionState& rtc) const {
    PowerDecision decision{};
    ++rtc.wake_count;
    ++rtc.cycles_since_publish;
    ++rtc.cycles_since_ota_check;

    // Low-battery protection takes precedence over normal telemetry intervals.
    if (battery_volts > 0.0f && battery_volts <= cfg_.low_battery_volts) {
        rtc.in_idle_sleep = 1U;
        decision.next_state = PowerState::LowBatterySleep;
        decision.sleep_duration_sec = cfg_.low_battery_sleep_sec;
        decision.enable_ext0_wake = false;
        decision.should_publish = (rtc.cycles_since_publish >= cfg_.force_heartbeat_cycles) ||
                                  (wake_reason == WakeReason::PowerOn);
        decision.should_check_ota = false;
        if (decision.should_publish) {
            rtc.cycles_since_publish = 0U;
            rtc.last_published_current_a = i_rms_a;
            rtc.last_published_power_w = active_power_w;
        }
        return decision;
    }

    // Event-driven EXT0 load-spike interrupt forces immediate active reporting.
    if (wake_reason == WakeReason::Ext0LoadInterrupt) {
        rtc.consecutive_idle_samples = 0U;
        rtc.in_idle_sleep = 0U;
        decision.next_state = PowerState::ActiveMonitoring;
        decision.sleep_duration_sec = cfg_.active_interval_sec;
        decision.enable_ext0_wake = false;
        decision.should_publish = true;
    } else if (i_rms_a < cfg_.idle_current_threshold_a) {
        ++rtc.consecutive_idle_samples;
        if (rtc.consecutive_idle_samples >= cfg_.idle_samples_before_sleep) {
            rtc.in_idle_sleep = 1U;
            decision.next_state = PowerState::IdleDeepSleep;
            decision.sleep_duration_sec = cfg_.idle_sleep_interval_sec;
            decision.enable_ext0_wake = true;
        } else {
            decision.next_state = PowerState::ActiveMonitoring;
            decision.sleep_duration_sec = cfg_.active_interval_sec;
            decision.enable_ext0_wake = false;
        }
    } else {
        rtc.consecutive_idle_samples = 0U;
        rtc.in_idle_sleep = 0U;
        decision.next_state = PowerState::ActiveMonitoring;
        decision.sleep_duration_sec = cfg_.active_interval_sec;
        decision.enable_ext0_wake = false;
    }

    // Delta-gated MQTT publishing avoids expensive Wi-Fi reconnects during steady idle.
    const float di = std::fabs(i_rms_a - rtc.last_published_current_a);
    const float dp = std::fabs(active_power_w - rtc.last_published_power_w);
    const bool delta_exceeded = (di >= cfg_.publish_current_delta_a) ||
                                (dp >= cfg_.publish_power_delta_w);
    const bool heartbeat_due = rtc.cycles_since_publish >= cfg_.force_heartbeat_cycles;

    if (wake_reason == WakeReason::PowerOn ||
        wake_reason == WakeReason::Ext0LoadInterrupt ||
        decision.next_state == PowerState::ActiveMonitoring ||
        delta_exceeded ||
        heartbeat_due) {
        decision.should_publish = true;
    } else {
        decision.should_publish = false;
    }

    if (decision.should_publish) {
        rtc.cycles_since_publish = 0U;
        rtc.last_published_current_a = i_rms_a;
        rtc.last_published_power_w = active_power_w;
    }

    // Piggyback periodic OTA checks onto an already-active Wi-Fi window.
    if (decision.should_publish &&
        battery_volts > cfg_.low_battery_volts + 0.15f &&
        rtc.cycles_since_ota_check >= cfg_.ota_check_interval_cycles) {
        decision.should_check_ota = true;
        decision.next_state = PowerState::OtaWindow;
        rtc.cycles_since_ota_check = 0U;
    }

    return decision;
}

float PowerManager::estimate_average_current_ma(const DutyCycleProfile& p) {
    if (p.cycle_period_s <= 0.0f) {
        return 0.0f;
    }

    const float meas_t = std::clamp(p.measure_duration_s, 0.0f, p.cycle_period_s);
    const float tx_prob = std::clamp(p.publish_probability, 0.0f, 1.0f);
    const float tx_t = std::clamp(p.wifi_tx_duration_s * tx_prob, 0.0f, p.cycle_period_s - meas_t);
    const float sleep_t = std::max(0.0f, p.cycle_period_s - meas_t - tx_t);

    const float charge_mas =
        (meas_t * p.measure_current_ma) +
        (tx_t * p.wifi_tx_current_ma) +
        (sleep_t * (p.sleep_current_ma + p.analog_front_end_ma));

    return charge_mas / p.cycle_period_s;
}

float PowerManager::estimate_battery_hours(float battery_capacity_mah, float avg_current_ma) {
    if (battery_capacity_mah <= 0.0f || avg_current_ma <= 0.0f) {
        return 0.0f;
    }
    return battery_capacity_mah / avg_current_ma;
}

float PowerManager::battery_soc_percent(float battery_volts,
                                        float empty_volts,
                                        float full_volts) {
    if (full_volts <= empty_volts) {
        return 0.0f;
    }
    const float pct = ((battery_volts - empty_volts) / (full_volts - empty_volts)) * 100.0f;
    return std::clamp(pct, 0.0f, 100.0f);
}

const char* PowerManager::state_name(PowerState state) {
    switch (state) {
        case PowerState::ActiveMonitoring:
            return "ACTIVE";
        case PowerState::IdleDeepSleep:
            return "IDLE_SLEEP";
        case PowerState::OtaWindow:
            return "OTA_WINDOW";
        case PowerState::LowBatterySleep:
            return "LOW_BAT_SLEEP";
        default:
            return "UNKNOWN";
    }
}

}  // namespace energy
