#include "drivers/adc_sampler.hpp"

#ifndef HOST_TEST
#include <Arduino.h>

namespace drivers {

AdcSampler::AdcSampler(int voltage_pin, int current_pin, int battery_pin)
    : voltage_pin_(voltage_pin), current_pin_(current_pin), battery_pin_(battery_pin) {}

void AdcSampler::begin() {
    analogReadResolution(12);
    analogSetPinAttenuation(voltage_pin_, ADC_11db);
    analogSetPinAttenuation(current_pin_, ADC_11db);
    analogSetPinAttenuation(battery_pin_, ADC_11db);
}

AdcBurst AdcSampler::sample_window(std::size_t sample_count,
                                   std::uint32_t sample_interval_us) const {
    AdcBurst burst{};
    burst.voltage_counts.resize(sample_count);
    burst.current_counts.resize(sample_count);

    const std::uint32_t start_us = micros();
    std::uint32_t next_tick_us = start_us;

    for (std::size_t n = 0U; n < sample_count; ++n) {
        burst.voltage_counts[n] = static_cast<std::uint16_t>(analogRead(voltage_pin_));
        burst.current_counts[n] = static_cast<std::uint16_t>(analogRead(current_pin_));

        next_tick_us += sample_interval_us;
        while (static_cast<std::int32_t>(micros() - next_tick_us) < 0) {
            // Short deterministic wait to keep uniform sampling spacing
        }
    }

    const std::uint32_t elapsed_us = micros() - start_us;
    burst.window_duration_s = static_cast<float>(elapsed_us) * 1e-6f;
    return burst;
}

float AdcSampler::read_battery_voltage(float divider_ratio, std::size_t averages) const {
    std::uint32_t sum_mv = 0U;
    for (std::size_t i = 0U; i < averages; ++i) {
        sum_mv += analogReadMilliVolts(battery_pin_);
    }
    const float avg_mv = static_cast<float>(sum_mv) / static_cast<float>(averages);
    return (avg_mv * 0.001f) * divider_ratio;
}

}  // namespace drivers
#endif  // HOST_TEST
