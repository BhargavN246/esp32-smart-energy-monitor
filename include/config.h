#pragma once

#include <cstdint>

namespace config {

// Firmware version metadata (overridden by PlatformIO build flags)
#ifndef FW_VERSION
#define FW_VERSION "1.2.0"
#endif

#ifndef FW_VERSION_CODE
#define FW_VERSION_CODE 10200U
#endif

inline constexpr const char* kDeviceId = "esp32-energy-01";
inline constexpr const char* kFirmwareVersion = FW_VERSION;
inline constexpr std::uint32_t kFirmwareVersionCode = FW_VERSION_CODE;

// ESP32 GPIO assignments (all analog sensors on ADC1 to coexist with Wi-Fi)
inline constexpr int kPinCurrentAdc = 34;      // ADC1_CH6: SCT-013 CT (DC-biased 1.65 V)
inline constexpr int kPinVoltageAdc = 35;      // ADC1_CH7: ZMPT101B AC voltage transformer
inline constexpr int kPinBatteryAdc = 32;      // ADC1_CH4: 2:1 resistor divider for Li-ion Vbat
inline constexpr int kPinLoadWakeExt0 = 33;    // RTC GPIO EXT0: LM393 load-spike comparator
inline constexpr int kPinStatusLed = 2;        // Onboard status LED

// AC measurement & ADC parameters
inline constexpr float kMainsFrequencyHz = 50.0f;       // Set 60.0f for 60 Hz regions
inline constexpr float kAdcRefVoltage = 3.3f;
inline constexpr std::uint32_t kAdcMaxCounts = 4095U;   // 12-bit SAR ADC
inline constexpr std::size_t kSamplesPerWindow = 400U;  // ~10 cycles @ 2 kS/s (50 Hz)
inline constexpr std::uint32_t kSampleIntervalUs = 500U;

// Default calibration constants (tune against reference true-RMS meter)
inline constexpr float kDefaultVoltageCal = 234.5f;     // Vrms per Vadc_rms
inline constexpr float kDefaultCurrentCal = 30.0f;      // Arms per Vadc_rms (SCT-013-030)
inline constexpr float kDefaultPhaseCal = 1.7f;         // Linear sample-lag compensation
inline constexpr float kIdleCurrentFloorA = 0.03f;      // Noise squelch below 30 mA

// Low-power deep-sleep & adaptive sampling policy
inline constexpr float kIdleLoadThresholdA = 0.15f;     // ~35 W @ 230 Vrms
inline constexpr std::uint32_t kIdleSamplesBeforeSleep = 3U;
inline constexpr std::uint32_t kActiveIntervalSec = 5U;     // Active load telemetry interval
inline constexpr std::uint32_t kIdleSleepIntervalSec = 30U; // Idle deep-sleep RTC timer
inline constexpr float kLowBatteryVolts = 3.35f;            // Enter conservation sleep
inline constexpr std::uint32_t kLowBatterySleepSec = 120U;
inline constexpr float kBatteryFullVolts = 4.20f;
inline constexpr float kBatteryEmptyVolts = 3.20f;
inline constexpr float kBatteryDividerRatio = 2.0f;

// Telemetry delta gating (skip Wi-Fi connect during steady idle)
inline constexpr float kPublishCurrentDeltaA = 0.05f;
inline constexpr float kPublishPowerDeltaW = 10.0f;
inline constexpr std::uint32_t kForceHeartbeatCycles = 6U; // Force MQTT heartbeat every ~3 min idle

// MQTT topic hierarchy (local Mosquitto broker)
inline constexpr const char* kMqttTelemetryTopic = "energy/esp32-energy-01/telemetry";
inline constexpr const char* kMqttStatusTopic = "energy/esp32-energy-01/status";
inline constexpr const char* kMqttOtaCmdTopic = "energy/esp32-energy-01/ota/cmd";
inline constexpr std::uint32_t kOtaCheckIntervalCycles = 12U;

// Battery simulation / estimator defaults (2500 mAh Li-ion cell)
inline constexpr float kBatteryCapacityMah = 2500.0f;

// Security defaults
inline constexpr std::uint32_t kWifiConnectTimeoutMs = 10000U;
inline constexpr std::uint32_t kMqttConnectTimeoutMs = 5000U;

}  // namespace config
