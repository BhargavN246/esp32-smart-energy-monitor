# Low-Power Smart Energy Monitor with OTA Updates

Battery-aware **ESP32 + Embedded C++17** IoT power monitoring node measuring **AC voltage, current, real/apparent/reactive power, and power factor** with **current transformers (SCT-013 / ZMPT101B)**, adaptive **deep-sleep + EXT0 event-driven interrupts**, **secure dual-partition HTTPS OTA updates (SHA-256 + anti-rollback)**, and lightweight **MQTT telemetry** to a local Mosquitto broker dashboard.

![CI](https://github.com/BhargavN246/esp32-smart-energy-monitor/actions/workflows/ci.yml/badge.svg)

---

## Key Features

- **AC Power Metrology (<2% Simulated Calibration Error)** — Hardware-independent `EnergyMeter` performs mid-rail DC bias removal, linear phase-lag interpolation for muxed SAR ADC reads, true-RMS `V`/`I`, active/apparent/reactive power, power factor, idle noise squelch, and RTC-persisted `Wh` accumulation. Verified across 5 synthetic 50 Hz load cases (max power error **1.29%** in `dashboard/calibration_check.py`).
- **Adaptive Deep-Sleep & Event-Driven Interrupts** — Transitions to RTC deep sleep (`30 s` idle timer + `EXT0` wake from an `LM393` load-spike comparator on `GPIO33`) with delta-gated Wi-Fi/MQTT publishing during steady idle intervals, keeping `RtcSessionState` in RTC slow SRAM.
- **Secure Dual-OTA Firmware Updates** — 4 MB A/B partition table (`partitions.csv`), TLS CA-verified manifest & binary pull, monotonic `version_code` anti-rollback, streaming SHA-256 verification (`mbedtls` on ESP32 / FIPS 180-4 in host tests), constant-time digest comparison, and `esp_ota_mark_app_valid_cancel_rollback()` boot confirmation.
- **Lightweight Local MQTT Telemetry & Dashboard** — Compact JSON telemetry payloads with birth/LWT status topics, local Mosquitto broker template (`dashboard/broker_config/mosquitto.conf`), live Matplotlib & headless CLI subscriber dashboard, CSV export, and `--simulate` offline mode.
- **Host-Testable Core + GitHub Actions CI** — Pure C++17 core modules compile cleanly with CMake/CTest alongside Python simulation and unit tests.

---

## System Architecture

```mermaid
flowchart LR
    V["ZMPT101B<br/>(AC Voltage)"] -->|ADC1_CH7 / GPIO35| ESP["ESP32-WROOM-32<br/>EnergyMeter + PowerManager"]
    I["SCT-013 CT<br/>(AC Current)"] -->|ADC1_CH6 / GPIO34| ESP
    C["LM393 Comparator<br/>(Load Spike)"] -->|RTC EXT0 / GPIO33| ESP
    BAT["Li-ion Divider"] -->|ADC1_CH4 / GPIO32| ESP
    ESP -->|TLS MQTT :8883| MQ["Local Mosquitto Broker"]
    ESP -->|HTTPS + SHA-256| OTA["OTA Manifest & Firmware"]
    MQ --> DASH["Python Energy Dashboard<br/>(CLI / Matplotlib / CSV)"]
```

---

## Repository Layout

```text
esp32-smart-energy-monitor/
├── include/
│   ├── config.h                     # Pins, calibration defaults, sleep & MQTT settings
│   └── secrets.example.h            # Wi-Fi, broker, TLS CA & OTA URL template
├── src/
│   ├── core/                        # Hardware-independent C++17 modules (host-testable)
│   │   ├── energy_meter.{hpp,cpp}   # True-RMS V/I, P/S/Q, PF, phase comp, Wh accumulator
│   │   ├── power_manager.{hpp,cpp}  # Idle deep-sleep FSM, EXT0 wake, battery estimator
│   │   ├── mqtt_payload.{hpp,cpp}   # Compact JSON telemetry & LWT status encoders
│   │   └── ota_security.{hpp,cpp}   # FIPS 180-4 SHA-256, manifest parser, anti-rollback
│   ├── drivers/                     # ESP32 hardware adapters (Arduino / ESP-IDF)
│   │   ├── adc_sampler.{hpp,cpp}    # ADC1 burst sampling & Vbat averaging
│   │   ├── sleep_controller.{hpp,cpp} # RTC timer + EXT0 deep-sleep controller
│   │   ├── mqtt_client.{hpp,cpp}    # Short-lived Wi-Fi + TLS PubSubClient publisher
│   │   └── ota_updater.{hpp,cpp}    # HTTPS streaming OTA + mbedTLS SHA-256 + rollback
│   └── main.cpp                     # Wake -> sample -> decide -> publish/OTA -> sleep loop
├── dashboard/
│   ├── broker_config/mosquitto.conf # Local Mosquitto broker configuration
│   ├── calibration_check.py         # Synthetic load accuracy verification (<2%)
│   ├── battery_model.py             # Datasheet-based idle battery runtime simulation
│   ├── simulator.py                 # Offline / live MQTT telemetry generator
│   ├── energy_dashboard.py          # Live Matplotlib + headless CLI dashboard
│   └── requirements.txt
├── tests/
│   ├── test_energy_meter.cpp        # True-RMS, PF, <2% error & noise-floor C++ tests
│   ├── test_power_manager.cpp       # Idle FSM, EXT0 wake, JSON codec & battery C++ tests
│   ├── test_ota_security.cpp        # NIST SHA-256, anti-rollback & TLS policy C++ tests
│   └── test_python_suite.py         # Python calibration, battery & dashboard tests
├── docs/
│   ├── architecture.md              # Signal conditioning, state machine & MQTT contract
│   └── ota_security.md              # Dual-OTA layout, sequence diagram & security rules
├── partitions.csv                   # Dual-OTA 4 MB flash partition table
├── platformio.ini                   # PlatformIO firmware build config (esp32dev)
├── CMakeLists.txt                   # Host C++17 unit-test build
└── .github/workflows/ci.yml         # Ubuntu CI for C++17 & Python suites
```

---

## Reference Hardware Pinout (ESP32 DevKit v1)

| Signal | ESP32 Pin | Peripheral | Sensor / Notes |
| --- | --- | --- | --- |
| AC Current | `GPIO34` | `ADC1_CH6` | SCT-013-030 CT, biased to 1.65 V (ADC1 coexists with Wi-Fi) |
| AC Voltage | `GPIO35` | `ADC1_CH7` | ZMPT101B isolated voltage transformer |
| Battery Sense | `GPIO32` | `ADC1_CH4` | 2:1 resistor divider from Li-ion cell |
| Load Wake IRQ | `GPIO33` | `RTC EXT0` | LM393 comparator output (active HIGH on load spike) |
| Status LED | `GPIO2` | `GPIO` | Onboard LED (HIGH while awake) |

---

## Quickstart

### 1. Run Python Simulations & Dashboard (No Hardware Required)

```bash
python -m unittest discover -s tests -p "test_*.py" -v
python dashboard/calibration_check.py
python dashboard/battery_model.py

# Headless simulated dashboard + CSV export (stdlib only)
python dashboard/energy_dashboard.py --simulate --no-gui --count 10 --interval 0.2 --csv-out logs/sim.csv

# Live Matplotlib waveform dashboard (requires requirements.txt)
pip install -r dashboard/requirements.txt
python dashboard/energy_dashboard.py --simulate
```

### 2. Build & Run Host C++17 Unit Tests

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

### 3. Build & Flash ESP32 Firmware (PlatformIO)

```bash
cp include/secrets.example.h include/secrets.h
# Edit include/secrets.h with your Wi-Fi, local Mosquitto broker, Root CA PEM, and OTA URL
pio run -e esp32dev -t upload
pio device monitor -b 115200
```

### 4. Start Local Mosquitto Broker & Subscribe

```bash
mosquitto -c dashboard/broker_config/mosquitto.conf
python dashboard/energy_dashboard.py --broker 127.0.0.1 --port 1883 --username energy_node --password CHANGE_ME
```

---

## Verified Simulation Output

- **Calibration Suite (`dashboard/calibration_check.py`):** All 5 synthetic load cases passed `<2%` error across voltage, current, active power, and `<0.02` power factor error; max absolute power error was **1.29%** (0.45 A light LED load with 3rd harmonic distortion and 2 LSB noise).
- **Battery Runtime Model (`dashboard/battery_model.py`):** Models a 2500 mAh Li-ion cell (85% usable capacity) using explicit nominal ESP32 current profiles — adaptive deep-sleep (`30 s`) + `EXT0` wake + delta-gated telemetry cuts simulated idle average current by **69.1%–81.5%** versus fixed `15 s` polling baselines. Actual runtime depends on Wi-Fi AP beacon timing, RSSI, temperature, and cell aging.

> **Verification Note:** Python unit tests, calibration checks, and battery simulations were executed locally on Python 3.14. Host C++17 tests and firmware builds are configured for GitHub Actions (`.github/workflows/ci.yml`) and PlatformIO (`platformio.ini`).

---

## License

MIT License — Copyright (c) 2026 Bhargav N. See [LICENSE](LICENSE).
