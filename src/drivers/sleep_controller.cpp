#include "drivers/sleep_controller.hpp"

#ifndef HOST_TEST
#include <Arduino.h>
#include <WiFi.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>

namespace drivers {

SleepController::SleepController(int ext0_gpio_pin) : ext0_gpio_pin_(ext0_gpio_pin) {}

energy::WakeReason SleepController::detect_wake_reason() const {
    const esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
    switch (cause) {
        case ESP_SLEEP_WAKEUP_TIMER:
            return energy::WakeReason::RtcTimer;
        case ESP_SLEEP_WAKEUP_EXT0:
            return energy::WakeReason::Ext0LoadInterrupt;
        case ESP_SLEEP_WAKEUP_UNDEFINED:
            return energy::WakeReason::PowerOn;
        default:
            return energy::WakeReason::SoftwareReset;
    }
}

void SleepController::enter_deep_sleep(std::uint32_t sleep_duration_sec,
                                       bool enable_ext0_wake) const {
    WiFi.disconnect(true, false);
    WiFi.mode(WIFI_OFF);

    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    const std::uint64_t sleep_us = static_cast<std::uint64_t>(sleep_duration_sec) * 1000000ULL;
    esp_sleep_enable_timer_wakeup(sleep_us);

    if (enable_ext0_wake) {
        const auto rtc_pin = static_cast<gpio_num_t>(ext0_gpio_pin_);
        rtc_gpio_init(rtc_pin);
        rtc_gpio_set_direction(rtc_pin, RTC_GPIO_MODE_INPUT_ONLY);
        rtc_gpio_pulldown_en(rtc_pin);
        rtc_gpio_pullup_dis(rtc_pin);
        esp_sleep_enable_ext0_wakeup(rtc_pin, 1);  // Wake on HIGH load-threshold edge
    }

    Serial.flush();
    esp_deep_sleep_start();
}

}  // namespace drivers
#endif  // HOST_TEST
