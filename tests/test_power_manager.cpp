#include "core/mqtt_payload.hpp"
#include "core/power_manager.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

void expect_true(const char* label, bool cond) {
    if (!cond) {
        std::fprintf(stderr, "FAIL [%s]\n", label);
        std::exit(1);
    }
}

void test_idle_deep_sleep_and_ext0_wake() {
    energy::PowerConfig cfg{};
    cfg.idle_current_threshold_a = 0.15f;
    cfg.idle_samples_before_sleep = 3U;
    cfg.active_interval_sec = 5U;
    cfg.idle_sleep_interval_sec = 30U;
    cfg.ota_check_interval_cycles = 100U;

    energy::PowerManager mgr(cfg);
    energy::RtcSessionState rtc{};

    // First two idle samples remain in short active interval
    auto d1 = mgr.evaluate(energy::WakeReason::PowerOn, 0.05f, 8.0f, 4.0f, rtc);
    expect_true("power on publishes", d1.should_publish);
    expect_true("sample 1 active", d1.next_state == energy::PowerState::ActiveMonitoring);

    auto d2 = mgr.evaluate(energy::WakeReason::RtcTimer, 0.05f, 8.0f, 4.0f, rtc);
    expect_true("sample 2 active", d2.next_state == energy::PowerState::ActiveMonitoring);

    // Third idle sample enters deep sleep with EXT0 interrupt armed
    auto d3 = mgr.evaluate(energy::WakeReason::RtcTimer, 0.05f, 8.0f, 4.0f, rtc);
    expect_true("sample 3 idle sleep", d3.next_state == energy::PowerState::IdleDeepSleep);
    expect_true("sample 3 30s sleep", d3.sleep_duration_sec == 30U);
    expect_true("sample 3 ext0 enabled", d3.enable_ext0_wake);
    expect_true("sample 3 delta gated", !d3.should_publish);

    // Sudden EXT0 load spike wakes immediately and publishes
    auto d4 = mgr.evaluate(energy::WakeReason::Ext0LoadInterrupt, 4.5f, 950.0f, 4.0f, rtc);
    expect_true("ext0 forces active", d4.next_state == energy::PowerState::ActiveMonitoring);
    expect_true("ext0 forces publish", d4.should_publish);
    expect_true("ext0 resets idle streak", rtc.consecutive_idle_samples == 0U);
}

void test_low_battery_and_ota_window() {
    energy::PowerConfig cfg{};
    cfg.low_battery_volts = 3.35f;
    cfg.low_battery_sleep_sec = 120U;
    cfg.ota_check_interval_cycles = 2U;

    energy::PowerManager mgr(cfg);
    energy::RtcSessionState rtc{};

    auto low = mgr.evaluate(energy::WakeReason::RtcTimer, 2.0f, 400.0f, 3.25f, rtc);
    expect_true("low battery state", low.next_state == energy::PowerState::LowBatterySleep);
    expect_true("low battery sleep 120s", low.sleep_duration_sec == 120U);
    expect_true("low battery disables ota", !low.should_check_ota);

    auto ok1 = mgr.evaluate(energy::WakeReason::RtcTimer, 2.0f, 400.0f, 3.95f, rtc);
    expect_true("healthy triggers ota window", ok1.should_check_ota);
    expect_true("ota state set", ok1.next_state == energy::PowerState::OtaWindow);
}

void test_mqtt_json_encoder() {
    energy::TelemetryFrame frame{};
    frame.sequence = 42U;
    frame.uptime_sec = 120U;
    frame.measurement.v_rms = 230.25f;
    frame.measurement.i_rms = 1.500f;
    frame.measurement.active_power_w = 310.80f;
    frame.measurement.apparent_power_va = 345.38f;
    frame.measurement.reactive_power_var = 150.10f;
    frame.measurement.power_factor = 0.900f;
    frame.measurement.energy_wh = 5.432f;
    frame.battery_volts = 3.98f;
    frame.battery_pct = 78.0f;
    frame.state = energy::PowerState::IdleDeepSleep;
    frame.wake_reason = energy::WakeReason::Ext0LoadInterrupt;
    frame.rssi_dbm = -61;

    char buf[320];
    const std::size_t n = energy::encode_telemetry_json(frame, buf, sizeof(buf));
    expect_true("telemetry json encoded", n > 0U);
    expect_true("contains ext0 wake", std::strstr(buf, "\"wk\":\"EXT0_LOAD\"") != nullptr);
    expect_true("contains pf", std::strstr(buf, "\"pf\":0.900") != nullptr);

    char small[8];
    expect_true("small buffer rejected", energy::encode_telemetry_json(frame, small, sizeof(small)) == 0U);
}

void test_battery_estimator_gain() {
    energy::DutyCycleProfile base{};
    base.sleep_current_ma = 0.80f;
    base.analog_front_end_ma = 0.08f;
    base.measure_current_ma = 42.0f;
    base.measure_duration_s = 0.25f;
    base.wifi_tx_current_ma = 145.0f;
    base.wifi_tx_duration_s = 1.80f;
    base.cycle_period_s = 15.0f;
    base.publish_probability = 0.50f;

    energy::DutyCycleProfile opt = base;
    opt.sleep_current_ma = 0.015f;
    opt.cycle_period_s = 30.0f;
    opt.publish_probability = 1.0f / 6.0f;

    const float base_h = energy::PowerManager::estimate_battery_hours(
        2125.0f, energy::PowerManager::estimate_average_current_ma(base));
    const float opt_h = energy::PowerManager::estimate_battery_hours(
        2125.0f, energy::PowerManager::estimate_average_current_ma(opt));
    const float gain_pct = ((opt_h - base_h) / base_h) * 100.0f;
    expect_true("runtime gain >= 45%", gain_pct >= 45.0f);
}

}  // namespace

int main() {
    test_idle_deep_sleep_and_ext0_wake();
    test_low_battery_and_ota_window();
    test_mqtt_json_encoder();
    test_battery_estimator_gain();
    std::puts("PASS: test_power_manager");
    return 0;
}
