#include "core/energy_meter.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

constexpr double kPi = 3.14159265358979323846;

void expect_near_pct(const char* label, double measured, double expected, double max_pct) {
    const double err_pct = std::fabs((measured - expected) / expected) * 100.0;
    if (err_pct >= max_pct) {
        std::fprintf(stderr,
                     "FAIL [%s]: measured=%.4f expected=%.4f err=%.3f%% (limit %.3f%%)\n",
                     label, measured, expected, err_pct, max_pct);
        std::exit(1);
    }
}

void expect_true(const char* label, bool cond) {
    if (!cond) {
        std::fprintf(stderr, "FAIL [%s]\n", label);
        std::exit(1);
    }
}

void test_load_accuracy(const char* name, double v_true, double i_true, double pf_true) {
    energy::CalibrationParams cal{};
    cal.voltage_cal = 234.5f;
    cal.current_cal = 30.0f;
    // Simulate 50 us SAR ADC mux delay at 500 us sample period -> phase_cal = 1.10
    cal.phase_cal = 1.10f;
    cal.current_noise_floor_a = 0.03f;

    energy::EnergyMeter meter(cal);

    constexpr std::size_t kSamples = 400U;  // 10 full 50 Hz cycles at 2 kS/s
    constexpr double kDt = 0.0005;
    constexpr double kMuxDelay = 0.00005;
    constexpr double kOmega = 2.0 * kPi * 50.0;
    constexpr double kBias = 1.65;
    const double phi = std::acos(pf_true);

    std::vector<std::uint16_t> v_counts(kSamples);
    std::vector<std::uint16_t> i_counts(kSamples);

    const double v_peak = (v_true * std::sqrt(2.0)) / cal.voltage_cal;
    const double i_peak = (i_true * std::sqrt(2.0)) / cal.current_cal;

    for (std::size_t n = 0U; n < kSamples; ++n) {
        const double tv = static_cast<double>(n) * kDt;
        const double ti = tv + kMuxDelay;
        const double vv = kBias + v_peak * std::sin(kOmega * tv);
        const double ii = kBias + i_peak * std::sin(kOmega * ti - phi);
        v_counts[n] = static_cast<std::uint16_t>(std::lround((vv / 3.3) * 4095.0));
        i_counts[n] = static_cast<std::uint16_t>(std::lround((ii / 3.3) * 4095.0));
    }

    const energy::Measurement m =
        meter.compute_from_adc(v_counts.data(), i_counts.data(), kSamples, 3.3f, 4095U, 0.2f);
    expect_true("valid measurement", m.valid);
    expect_near_pct(name, m.v_rms, v_true, 2.0);
    expect_near_pct(name, m.i_rms, i_true, 2.0);
    expect_near_pct(name, m.active_power_w, v_true * i_true * pf_true, 2.0);
    expect_true(name, std::fabs(m.power_factor - pf_true) < 0.02);
    expect_true("energy accumulated", m.energy_wh > 0.0f);
}

void test_noise_floor_and_null_inputs() {
    energy::EnergyMeter meter;
    const energy::Measurement bad = meter.compute_from_volts(nullptr, nullptr, 10U);
    expect_true("null inputs invalid", !bad.valid);

    std::vector<float> v(200U, 1.65f);
    std::vector<float> i(200U, 1.65f);
    const energy::Measurement idle = meter.compute_from_volts(v.data(), i.data(), v.size(), 0.2f);
    expect_true("idle valid", idle.valid);
    expect_true("idle current squelched", idle.i_rms == 0.0f);
    expect_true("idle active power zero", idle.active_power_w == 0.0f);
    expect_true("idle pf zero", idle.power_factor == 0.0f);
}

}  // namespace

int main() {
    test_load_accuracy("resistive_10a_pf1", 230.0, 10.0, 1.00);
    test_load_accuracy("inductive_1.5a_pf0.72", 230.0, 1.5, 0.72);
    test_load_accuracy("motor_6.5a_pf0.80", 228.0, 6.5, 0.80);
    test_noise_floor_and_null_inputs();
    std::puts("PASS: test_energy_meter");
    return 0;
}
