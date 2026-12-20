#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace drivers {

struct AdcBurst {
    std::vector<std::uint16_t> voltage_counts;
    std::vector<std::uint16_t> current_counts;
    float window_duration_s = 0.0f;
};

// Burst-samples ESP32 ADC1 channels sequentially for AC voltage (ZMPT101B)
// and current transformer (SCT-013), plus Li-ion battery voltage.
class AdcSampler {
public:
    AdcSampler(int voltage_pin, int current_pin, int battery_pin);

    void begin();
    AdcBurst sample_window(std::size_t sample_count, std::uint32_t sample_interval_us) const;
    float read_battery_voltage(float divider_ratio = 2.0f, std::size_t averages = 16U) const;

private:
    int voltage_pin_;
    int current_pin_;
    int battery_pin_;
};

}  // namespace drivers
