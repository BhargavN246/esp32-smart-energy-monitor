#include "core/energy_meter.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace energy {

EnergyMeter::EnergyMeter(CalibrationParams params) : params_(params) {}

void EnergyMeter::set_calibration(const CalibrationParams& params) {
    params_ = params;
}

void EnergyMeter::restore_energy_wh(float energy_wh) {
    if (std::isfinite(energy_wh) && energy_wh >= 0.0f) {
        total_energy_wh_ = energy_wh;
    }
}

void EnergyMeter::reset_energy() {
    total_energy_wh_ = 0.0f;
}

Measurement EnergyMeter::compute_from_volts(const float* v_adc,
                                            const float* i_adc,
                                            std::size_t sample_count,
                                            float window_duration_s) {
    Measurement out{};
    if (v_adc == nullptr || i_adc == nullptr || sample_count < 2U) {
        return out;
    }

    // Pass 1: estimate DC bias of each channel (mid-rail ~1.65 V removal).
    double v_sum = 0.0;
    double i_sum = 0.0;
    for (std::size_t n = 0U; n < sample_count; ++n) {
        v_sum += static_cast<double>(v_adc[n]);
        i_sum += static_cast<double>(i_adc[n]);
    }
    const double v_dc = v_sum / static_cast<double>(sample_count);
    const double i_dc = i_sum / static_cast<double>(sample_count);

    // Pass 2: accumulate true-RMS and phase-compensated instantaneous power.
    // Linear interpolation compensates for muxed SAR ADC delay between
    // sequential voltage and current conversions and CT phase lead error.
    double v_sq_sum = 0.0;
    double i_sq_sum = 0.0;
    double p_sum = 0.0;

    const double phase_cal = static_cast<double>(params_.phase_cal);
    double v_prev = static_cast<double>(v_adc[0]) - v_dc;

    for (std::size_t n = 0U; n < sample_count; ++n) {
        const double v_curr = static_cast<double>(v_adc[n]) - v_dc;
        const double i_curr = static_cast<double>(i_adc[n]) - i_dc;

        const double v_shifted = (n == 0U)
                                     ? v_curr
                                     : (v_prev + phase_cal * (v_curr - v_prev));

        v_sq_sum += v_curr * v_curr;
        i_sq_sum += i_curr * i_curr;
        p_sum += v_shifted * i_curr;

        v_prev = v_curr;
    }

    const double inv_n = 1.0 / static_cast<double>(sample_count);
    double v_rms = std::sqrt(v_sq_sum * inv_n) * static_cast<double>(params_.voltage_cal) -
                   static_cast<double>(params_.voltage_offset_v);
    double i_rms = std::sqrt(i_sq_sum * inv_n) * static_cast<double>(params_.current_cal) -
                   static_cast<double>(params_.current_offset_a);

    if (v_rms < 0.0) {
        v_rms = 0.0;
    }
    if (i_rms < 0.0 || i_rms < static_cast<double>(params_.current_noise_floor_a)) {
        i_rms = 0.0;
    }

    const double active_raw = (p_sum * inv_n) *
                              static_cast<double>(params_.voltage_cal) *
                              static_cast<double>(params_.current_cal);
    const double apparent = v_rms * i_rms;

    double active = 0.0;
    double reactive = 0.0;
    double pf = 0.0;

    if (i_rms > 0.0 && apparent >= static_cast<double>(params_.min_apparent_power_va)) {
        active = std::clamp(active_raw, -apparent, apparent);
        pf = std::clamp(active / apparent, -1.0, 1.0);
        const double q_sq = std::max(0.0, apparent * apparent - active * active);
        reactive = std::sqrt(q_sq);
    }

    if (window_duration_s > 0.0f && active > 0.0) {
        total_energy_wh_ += static_cast<float>(active * (static_cast<double>(window_duration_s) / 3600.0));
    }

    out.v_rms = static_cast<float>(v_rms);
    out.i_rms = static_cast<float>(i_rms);
    out.active_power_w = static_cast<float>(active);
    out.apparent_power_va = static_cast<float>(apparent);
    out.reactive_power_var = static_cast<float>(reactive);
    out.power_factor = static_cast<float>(pf);
    out.energy_wh = total_energy_wh_;
    out.sample_count = sample_count;
    out.valid = true;
    return out;
}

Measurement EnergyMeter::compute_from_adc(const std::uint16_t* v_counts,
                                          const std::uint16_t* i_counts,
                                          std::size_t sample_count,
                                          float v_ref,
                                          std::uint32_t max_counts,
                                          float window_duration_s) {
    if (v_counts == nullptr || i_counts == nullptr || sample_count < 2U || max_counts == 0U) {
        return Measurement{};
    }

    std::vector<float> v_adc(sample_count);
    std::vector<float> i_adc(sample_count);
    const float scale = v_ref / static_cast<float>(max_counts);

    for (std::size_t n = 0U; n < sample_count; ++n) {
        v_adc[n] = static_cast<float>(v_counts[n]) * scale;
        i_adc[n] = static_cast<float>(i_counts[n]) * scale;
    }

    return compute_from_volts(v_adc.data(), i_adc.data(), sample_count, window_duration_s);
}

}  // namespace energy
