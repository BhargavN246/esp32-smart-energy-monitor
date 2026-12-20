#pragma once

#include <cstddef>
#include <cstdint>

namespace energy {

struct CalibrationParams {
    float voltage_cal = 234.5f;      // Vrms per volt at ADC pin
    float current_cal = 30.0f;       // Arms per volt at ADC pin
    float phase_cal = 1.7f;          // Linear phase-lag interpolation factor
    float voltage_offset_v = 0.0f;   // Optional residual voltage offset override
    float current_offset_a = 0.0f;   // Optional residual current offset override
    float current_noise_floor_a = 0.03f;
    float min_apparent_power_va = 1.0f;
};

struct Measurement {
    float v_rms = 0.0f;              // True RMS AC voltage (V)
    float i_rms = 0.0f;              // True RMS AC current (A)
    float active_power_w = 0.0f;     // Real power P (W)
    float apparent_power_va = 0.0f;  // Apparent power S (VA)
    float reactive_power_var = 0.0f; // Reactive power Q (VAR)
    float power_factor = 0.0f;       // cos(phi), clamped to [-1.0, 1.0]
    float energy_wh = 0.0f;          // Cumulative active energy (Wh)
    std::size_t sample_count = 0U;
    bool valid = false;
};

// Hardware-independent AC power metrology processor.
// Accepts raw interleaved or paired ADC voltage/current samples (in Volts at
// the ADC pin) and computes true-RMS voltage, current, real/apparent/reactive
// power, power factor with linear phase-shift compensation, and cumulative Wh.
class EnergyMeter {
public:
    explicit EnergyMeter(CalibrationParams params = CalibrationParams{});

    void set_calibration(const CalibrationParams& params);
    const CalibrationParams& calibration() const { return params_; }

    // Process a synchronous burst of N voltage/current samples (in Volts at ADC pin).
    // Returns false if input pointers are null or sample_count < 2.
    Measurement compute_from_volts(const float* v_adc,
                                   const float* i_adc,
                                   std::size_t sample_count,
                                   float window_duration_s = 0.0f);

    // Convenience helper converting 12-bit SAR ADC counts to Volts.
    Measurement compute_from_adc(const std::uint16_t* v_counts,
                                 const std::uint16_t* i_counts,
                                 std::size_t sample_count,
                                 float v_ref = 3.3f,
                                 std::uint32_t max_counts = 4095U,
                                 float window_duration_s = 0.0f);

    float total_energy_wh() const { return total_energy_wh_; }
    void restore_energy_wh(float energy_wh);
    void reset_energy();

private:
    CalibrationParams params_;
    float total_energy_wh_ = 0.0f;
};

}  // namespace energy
