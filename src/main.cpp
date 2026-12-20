#ifndef HOST_TEST
#include <Arduino.h>

#include "config.h"
#include "core/energy_meter.hpp"
#include "core/mqtt_payload.hpp"
#include "core/power_manager.hpp"
#include "drivers/adc_sampler.hpp"
#include "drivers/mqtt_client.hpp"
#include "drivers/ota_updater.hpp"
#include "drivers/sleep_controller.hpp"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif

// Retained across ESP32 deep-sleep cycles in RTC slow SRAM.
RTC_DATA_ATTR static energy::RtcSessionState g_rtc_state{};
RTC_DATA_ATTR static std::uint32_t g_boot_uptime_sec = 0U;

void setup() {
    Serial.begin(115200);
    delay(20);
    pinMode(config::kPinStatusLed, OUTPUT);
    digitalWrite(config::kPinStatusLed, HIGH);

    drivers::SleepController sleep_ctrl(config::kPinLoadWakeExt0);
    const energy::WakeReason wake_reason = sleep_ctrl.detect_wake_reason();

    drivers::AdcSampler adc(config::kPinVoltageAdc, config::kPinCurrentAdc, config::kPinBatteryAdc);
    adc.begin();

    energy::CalibrationParams cal{};
    cal.voltage_cal = config::kDefaultVoltageCal;
    cal.current_cal = config::kDefaultCurrentCal;
    cal.phase_cal = config::kDefaultPhaseCal;
    cal.current_noise_floor_a = config::kIdleCurrentFloorA;

    energy::EnergyMeter meter(cal);
    meter.restore_energy_wh(g_rtc_state.cumulative_energy_wh);

    const drivers::AdcBurst burst = adc.sample_window(config::kSamplesPerWindow,
                                                      config::kSampleIntervalUs);
    const energy::Measurement meas = meter.compute_from_adc(
        burst.voltage_counts.data(),
        burst.current_counts.data(),
        burst.voltage_counts.size(),
        config::kAdcRefVoltage,
        config::kAdcMaxCounts,
        burst.window_duration_s);
    g_rtc_state.cumulative_energy_wh = meter.total_energy_wh();

    const float v_bat = adc.read_battery_voltage(config::kBatteryDividerRatio);
    const float soc = energy::PowerManager::battery_soc_percent(
        v_bat, config::kBatteryEmptyVolts, config::kBatteryFullVolts);

    energy::PowerConfig pwr_cfg{};
    pwr_cfg.idle_current_threshold_a = config::kIdleLoadThresholdA;
    pwr_cfg.idle_samples_before_sleep = config::kIdleSamplesBeforeSleep;
    pwr_cfg.active_interval_sec = config::kActiveIntervalSec;
    pwr_cfg.idle_sleep_interval_sec = config::kIdleSleepIntervalSec;
    pwr_cfg.low_battery_sleep_sec = config::kLowBatterySleepSec;
    pwr_cfg.low_battery_volts = config::kLowBatteryVolts;
    pwr_cfg.publish_current_delta_a = config::kPublishCurrentDeltaA;
    pwr_cfg.publish_power_delta_w = config::kPublishPowerDeltaW;
    pwr_cfg.force_heartbeat_cycles = config::kForceHeartbeatCycles;
    pwr_cfg.ota_check_interval_cycles = config::kOtaCheckIntervalCycles;

    energy::PowerManager power_mgr(pwr_cfg);
    const energy::PowerDecision decision = power_mgr.evaluate(
        wake_reason, meas.i_rms, meas.active_power_w, v_bat, g_rtc_state);

    Serial.printf("[PWR] wake=%s V=%.1fV I=%.3fA P=%.1fW PF=%.2f Vbat=%.2fV state=%s pub=%d ota=%d sleep=%us\n",
                  energy::wake_reason_name(wake_reason),
                  meas.v_rms,
                  meas.i_rms,
                  meas.active_power_w,
                  meas.power_factor,
                  v_bat,
                  energy::PowerManager::state_name(decision.next_state),
                  decision.should_publish ? 1 : 0,
                  decision.should_check_ota ? 1 : 0,
                  static_cast<unsigned>(decision.sleep_duration_sec));

    drivers::OtaConfig ota_cfg{};
    ota_cfg.manifest_url = OTA_MANIFEST_URL;
    ota_cfg.root_ca_pem = (OTA_ALLOW_INSECURE_DEV != 0) ? nullptr : kRootCaCertPem;
    ota_cfg.current_version_code = config::kFirmwareVersionCode;
    ota_cfg.allow_insecure_dev = (OTA_ALLOW_INSECURE_DEV != 0);
    drivers::OtaUpdater ota(ota_cfg);

    // Mark newly flashed OTA partition valid after surviving boot & sampling.
    ota.mark_current_app_valid();

    if (decision.should_publish || decision.should_check_ota) {
        drivers::MqttConfig mqtt_cfg{};
        mqtt_cfg.wifi_ssid = WIFI_SSID;
        mqtt_cfg.wifi_password = WIFI_PASSWORD;
        mqtt_cfg.broker_host = MQTT_BROKER_HOST;
        mqtt_cfg.broker_port = MQTT_BROKER_PORT;
        mqtt_cfg.use_tls = (MQTT_USE_TLS != 0);
        mqtt_cfg.root_ca_pem = kRootCaCertPem;
        mqtt_cfg.username = MQTT_USERNAME;
        mqtt_cfg.password = MQTT_PASSWORD;
        mqtt_cfg.device_id = config::kDeviceId;
        mqtt_cfg.firmware_version = config::kFirmwareVersion;
        mqtt_cfg.telemetry_topic = config::kMqttTelemetryTopic;
        mqtt_cfg.status_topic = config::kMqttStatusTopic;
        mqtt_cfg.wifi_timeout_ms = config::kWifiConnectTimeoutMs;
        mqtt_cfg.mqtt_timeout_ms = config::kMqttConnectTimeoutMs;

        drivers::MqttTelemetryClient mqtt(mqtt_cfg);
        if (mqtt.connect_wifi()) {
            if (decision.should_publish) {
                energy::TelemetryFrame frame{};
                frame.device_id = config::kDeviceId;
                frame.firmware_version = config::kFirmwareVersion;
                frame.sequence = g_rtc_state.wake_count;
                frame.uptime_sec = g_boot_uptime_sec;
                frame.measurement = meas;
                frame.battery_volts = v_bat;
                frame.battery_pct = soc;
                frame.state = decision.next_state;
                frame.wake_reason = wake_reason;
                frame.rssi_dbm = mqtt.rssi_dbm();

                const bool published = mqtt.publish_telemetry(frame);
                Serial.printf("[MQTT] publish=%s\n", published ? "OK" : "FAIL");
            }

            if (decision.should_check_ota) {
                const energy::OtaVerifyResult ota_res = ota.check_and_update();
                Serial.printf("[OTA] status=%s\n", energy::ota_verify_result_name(ota_res));
            }

            mqtt.disconnect_wifi();
        } else {
            Serial.println("[WIFI] Connection timeout; deferring publish.");
        }
    }

    g_boot_uptime_sec += decision.sleep_duration_sec;
    digitalWrite(config::kPinStatusLed, LOW);
    sleep_ctrl.enter_deep_sleep(decision.sleep_duration_sec, decision.enable_ext0_wake);
}

void loop() {
    // Unreachable: ESP32 re-enters setup() after every deep-sleep wake.
}
#endif  // HOST_TEST
