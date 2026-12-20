"""Reproducible battery runtime simulation comparing idle-interval power modes.

Uses explicit ESP32-WROOM-32 datasheet-inspired current profiles to compare:
  1. Baseline fixed-interval polling (periodic 15 s wake + full Wi-Fi/MQTT tx)
  2. Optimized adaptive deep-sleep + EXT0 interrupt + delta-gated telemetry
     (30 s idle RTC timer, immediate EXT0 wake on load spike, periodic heartbeat)

Note: These are *simulated* battery runtime estimates for a 2500 mAh Li-ion
cell assuming 85% usable capacity derating — not bench-measured cell curves.
"""

from __future__ import annotations

from dataclasses import dataclass


@dataclass(frozen=True)
class DutyCycleProfile:
    name: str
    sleep_current_ma: float        # ESP32 deep sleep (~15 uA) or light sleep (~800 uA)
    analog_front_end_ma: float     # CT bias divider + LM393 comparator quiescent
    measure_current_ma: float      # CPU @ 80 MHz, Wi-Fi off, ADC burst
    measure_duration_s: float
    wifi_tx_current_ma: float      # Avg current during Wi-Fi connect + TLS MQTT publish
    wifi_tx_duration_s: float
    cycle_period_s: float
    publish_probability: float     # Fraction of wakeups that trigger Wi-Fi/MQTT tx


@dataclass(frozen=True)
class BatteryComparison:
    battery_capacity_mah: float
    usable_fraction: float
    baseline_avg_ma: float
    optimized_avg_ma: float
    baseline_hours: float
    optimized_hours: float
    runtime_gain_pct: float
    current_reduction_pct: float


def estimate_average_current_ma(profile: DutyCycleProfile) -> float:
    meas_t = min(max(profile.measure_duration_s, 0.0), profile.cycle_period_s)
    tx_prob = min(max(profile.publish_probability, 0.0), 1.0)
    tx_t = min(max(profile.wifi_tx_duration_s * tx_prob, 0.0), profile.cycle_period_s - meas_t)
    sleep_t = max(0.0, profile.cycle_period_s - meas_t - tx_t)

    charge_mas = (
        meas_t * profile.measure_current_ma
        + tx_t * profile.wifi_tx_current_ma
        + sleep_t * (profile.sleep_current_ma + profile.analog_front_end_ma)
    )
    return charge_mas / profile.cycle_period_s


def simulate_idle_comparison(
    battery_capacity_mah: float = 2500.0,
    usable_fraction: float = 0.85,
) -> tuple[DutyCycleProfile, DutyCycleProfile, BatteryComparison]:
    """Compare baseline fixed wake vs. adaptive deep-sleep + EXT0 during idle load."""
    baseline = DutyCycleProfile(
        name="Baseline (Light-Sleep / 15s Fixed Wake, No Delta Gate)",
        sleep_current_ma=0.80,
        analog_front_end_ma=0.08,
        measure_current_ma=42.0,
        measure_duration_s=0.25,
        wifi_tx_current_ma=145.0,
        wifi_tx_duration_s=1.80,
        cycle_period_s=15.0,
        publish_probability=0.50,
    )

    optimized = DutyCycleProfile(
        name="Optimized (Deep-Sleep + EXT0 + Delta-Gated 30s Idle)",
        sleep_current_ma=0.015,
        analog_front_end_ma=0.08,
        measure_current_ma=42.0,
        measure_duration_s=0.25,
        wifi_tx_current_ma=145.0,
        wifi_tx_duration_s=1.80,
        cycle_period_s=30.0,
        publish_probability=1.0 / 6.0,  # Force heartbeat every 6th idle cycle (~3 min)
    )

    # Also model a conservative comparison where baseline already uses deep sleep
    # (fixed 15 s wake, always publishing) vs. adaptive 30 s + delta-gating.
    base_avg = estimate_average_current_ma(baseline)
    opt_avg = estimate_average_current_ma(optimized)
    usable_mah = battery_capacity_mah * usable_fraction
    base_h = usable_mah / base_avg
    opt_h = usable_mah / opt_avg
    gain_pct = ((opt_h - base_h) / base_h) * 100.0
    red_pct = ((base_avg - opt_avg) / base_avg) * 100.0

    return (
        baseline,
        optimized,
        BatteryComparison(
            battery_capacity_mah=battery_capacity_mah,
            usable_fraction=usable_fraction,
            baseline_avg_ma=base_avg,
            optimized_avg_ma=opt_avg,
            baseline_hours=base_h,
            optimized_hours=opt_h,
            runtime_gain_pct=gain_pct,
            current_reduction_pct=red_pct,
        ),
    )


def simulate_deep_sleep_only_baseline(
    battery_capacity_mah: float = 2500.0,
    usable_fraction: float = 0.85,
) -> BatteryComparison:
    """Stricter comparison: both use deep sleep, optimized adds EXT0 + adaptive 30 s idle."""
    base_ds = DutyCycleProfile(
        name="Fixed Deep-Sleep (15s Timer, Always Check/Publish)",
        sleep_current_ma=0.015,
        analog_front_end_ma=0.08,
        measure_current_ma=42.0,
        measure_duration_s=0.25,
        wifi_tx_current_ma=145.0,
        wifi_tx_duration_s=0.35,
        cycle_period_s=15.0,
        publish_probability=1.0,
    )
    opt_ds = DutyCycleProfile(
        name="Adaptive Deep-Sleep (30s Idle + EXT0 Wake + Delta Gate)",
        sleep_current_ma=0.015,
        analog_front_end_ma=0.08,
        measure_current_ma=42.0,
        measure_duration_s=0.25,
        wifi_tx_current_ma=145.0,
        wifi_tx_duration_s=0.35,
        cycle_period_s=30.0,
        publish_probability=0.5,
    )
    base_avg = estimate_average_current_ma(base_ds)
    opt_avg = estimate_average_current_ma(opt_ds)
    usable_mah = battery_capacity_mah * usable_fraction
    base_h = usable_mah / base_avg
    opt_h = usable_mah / opt_avg
    return BatteryComparison(
        battery_capacity_mah=battery_capacity_mah,
        usable_fraction=usable_fraction,
        baseline_avg_ma=base_avg,
        optimized_avg_ma=opt_avg,
        baseline_hours=base_h,
        optimized_hours=opt_h,
        runtime_gain_pct=((opt_h - base_h) / base_h) * 100.0,
        current_reduction_pct=((base_avg - opt_avg) / base_avg) * 100.0,
    )


def main() -> int:
    base, opt, cmp_main = simulate_idle_comparison()
    strict = simulate_deep_sleep_only_baseline()

    print("=== ESP32 Smart Energy Monitor — Simulated Idle Battery Runtime Model ===")
    print(f"Cell: {cmp_main.battery_capacity_mah:.0f} mAh Li-ion (usable: {cmp_main.usable_fraction * 100:.0f}%)")
    print()
    print("[A] Light-Sleep Baseline vs. Adaptive Deep-Sleep + EXT0 + Delta Gating")
    print(f"  {base.name:<56} {cmp_main.baseline_avg_ma:>7.3f} mA  ({cmp_main.baseline_hours / 24:.1f} days)")
    print(f"  {opt.name:<56} {cmp_main.optimized_avg_ma:>7.3f} mA  ({cmp_main.optimized_hours / 24:.1f} days)")
    print(f"  Simulated runtime gain: +{cmp_main.runtime_gain_pct:.1f}%  (current -{cmp_main.current_reduction_pct:.1f}%)")
    print()
    print("[B] Apples-to-Apples Fast-Reconnect Deep-Sleep Comparison (15s vs Adaptive 30s)")
    print(f"  Fixed 15s deep-sleep avg current : {strict.baseline_avg_ma:>7.3f} mA  ({strict.baseline_hours / 24:.1f} days)")
    print(f"  Adaptive 30s + EXT0 avg current  : {strict.optimized_avg_ma:>7.3f} mA  ({strict.optimized_hours / 24:.1f} days)")
    print(f"  Simulated runtime gain           : +{strict.runtime_gain_pct:.1f}%  (current -{strict.current_reduction_pct:.1f}%)")
    print()
    print("Note: Modeled estimates based on nominal datasheet figures; actual battery")
    print("life depends on Wi-Fi AP beacon timing, RSSI, ambient temperature, and cell aging.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
