# System Architecture

## 1. Overview

The **ESP32 Smart Energy Monitor** alternates between short, deterministic AC measurement bursts and ultra-low-power RTC deep sleep. All AC metrology, power-state transitions, MQTT serialization, and OTA security checks live in hardware-independent C++17 modules under `src/core/` so they can be compiled and unit-tested directly on a desktop host via CMake/CTest.

```text
AC Mains (230 Vrms / 50 Hz)
  ├── ZMPT101B Voltage Transformer ──► GPIO35 (ADC1_CH7)
  ├── SCT-013 Current Transformer  ──► GPIO34 (ADC1_CH6)
  └── LM393 Load Threshold Comp.   ──► GPIO33 (RTC EXT0 Wake)
                                           │
                                  ESP32-WROOM-32
                           ┌───────────────────────────┐
                           │ 1. AdcSampler (400 pts)   │
                           │ 2. EnergyMeter (RMS/PF)   │
                           │ 3. PowerManager (FSM)     │
                           │ 4. MqttClient (TLS/JSON)  │
                           │ 5. OtaUpdater (A/B + SHA) │
                           └────────────┬──────────────┘
                                        │
                         ┌──────────────┴──────────────┐
                         ▼                             ▼
             Local Mosquitto Broker          HTTPS OTA Server
               (TLS port 8883)              (manifest.json + .bin)
                         │
                         ▼
          Python Energy Dashboard (CLI / Matplotlib)
```

---

## 2. Signal Conditioning & Calibration Math

Both sensor channels are biased to mid-rail ($\approx 1.65\text{ V}$) so the ESP32 12-bit SAR ADC (`ADC1`, `11 dB` attenuation) captures full bipolar AC waveforms without clipping.

- **DC offset removal:** Per-window mean subtraction removes resistor-divider drift and temperature bias.
- **Phase-lag compensation:** Sequential ADC reads introduce a small skew $\Delta t_{\text{mux}}$ between voltage and current samples. Linear interpolation shifts the voltage sample forward:
  $$v_{\text{shifted}}[n] = v[n-1] + \text{phase\_cal} \cdot (v[n] - v[n-1])$$
  where $\text{phase\_cal} \approx 1 + \Delta t_{\text{mux}} / \Delta t_s$ (plus minor CT phase-lead trim).
- **True-RMS & Power Triangle:**
  - $V_{\text{rms}} = k_v \sqrt{\frac{1}{N} \sum v[n]^2}$
  - $I_{\text{rms}} = k_i \sqrt{\frac{1}{N} \sum i[n]^2}$
  - $P = \frac{k_v k_i}{N} \sum v_{\text{shifted}}[n] \cdot i[n]$
  - $S = V_{\text{rms}} \cdot I_{\text{rms}}$, $\quad \text{PF} = \text{clamp}(P / S, -1, 1)$, $\quad Q = \sqrt{\max(0, S^2 - P^2)}$
- **Noise squelch:** Currents below `0.03 A` are zeroed to avoid drifting phantom wattage during standby.

### Simulated Calibration Verification

Running `python dashboard/calibration_check.py` (12-bit ADC quantization, 2 LSB Gaussian noise, 50 µs mux skew, 400 samples @ 2 kS/s):

| Load Case | V Error | I Error | P Error | PF Abs Error | Result |
| --- | ---: | ---: | ---: | ---: | :---: |
| Resistive Heater (10 A, PF 1.00) | -0.00% | +0.05% | +0.05% | 0.0000 | PASS |
| Desktop PSU (2.2 A, PF 0.92, 3rd harm.) | -0.00% | +0.21% | +0.23% | 0.0002 | PASS |
| Induction Fan (1.5 A, PF 0.72) | -0.00% | -0.10% | +0.24% | 0.0024 | PASS |
| Compressor Motor (6.5 A, PF 0.80) | -0.00% | -0.01% | +0.15% | 0.0013 | PASS |
| Light LED Load (0.45 A, PF 0.88, 3rd harm.) | -0.01% | +0.97% | +1.29% | 0.0029 | PASS |

Max absolute power error across the suite is **1.29%** (under the `<2%` target).

---

## 3. Low-Power State Machine & RTC Persistence

`RtcSessionState` is stored in `RTC_DATA_ATTR` slow SRAM so cumulative energy (`Wh`), idle streaks, publish throttling counters, and OTA check intervals survive deep sleep without flash wear.

| State | Trigger | Sleep Interval | EXT0 Wake | Wi-Fi / MQTT |
| --- | --- | --- | --- | --- |
| `ACTIVE` | Load `>= 0.15 A` or `EXT0` event | `5 s` | Disabled | Publishes every wake |
| `IDLE_SLEEP` | `>= 3` consecutive idle readings | `30 s` | **Enabled** | Delta-gated + heartbeat every 6 cycles |
| `OTA_WINDOW` | Periodic check counter & healthy battery | Follows load | Follows load | Piggybacks on active Wi-Fi session |
| `LOW_BAT_SLEEP` | `Vbat <= 3.35 V` | `120 s` | Disabled | Heartbeat only, OTA disabled |

Reproduce the nominal datasheet-based battery runtime estimates with:

```bash
python dashboard/battery_model.py
```

---

## 4. MQTT Topic & Payload Contract

| Topic | Direction | Retain | Purpose |
| --- | --- | --- | --- |
| `energy/esp32-energy-01/telemetry` | Node -> Broker | No | Compact JSON telemetry frame |
| `energy/esp32-energy-01/status` | Node -> Broker | Yes | Birth (`online: true`) & LWT (`online: false`) |
| `energy/esp32-energy-01/ota/cmd` | Reserved | No | Future push-triggered OTA check |

Example telemetry payload:

```json
{"id":"esp32-energy-01","fw":"1.2.0","seq":12,"up":60,"v":230.14,"i":3.842,"p":762.45,"s":884.19,"q":448.10,"pf":0.862,"wh":12.581,"vb":4.07,"soc":87.0,"st":"ACTIVE","wk":"RTC_TIMER","rssi":-58}
```
