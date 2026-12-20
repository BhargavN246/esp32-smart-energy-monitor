#pragma once

#include "core/power_manager.hpp"

#include <cstdint>

namespace drivers {

// Manages ESP32 RTC deep-sleep entry with timer wake and optional EXT0
// event-driven interrupt wake from an external LM393 load-spike comparator.
class SleepController {
public:
    explicit SleepController(int ext0_gpio_pin);

    energy::WakeReason detect_wake_reason() const;
    [[noreturn]] void enter_deep_sleep(std::uint32_t sleep_duration_sec,
                                       bool enable_ext0_wake) const;

private:
    int ext0_gpio_pin_;
};

}  // namespace drivers
