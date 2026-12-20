"""Synthetic AC waveform metrology & calibration accuracy verification.

Mirrors the exact algorithm in `src/core/energy_meter.cpp` (DC bias removal,
linear phase-lag interpolation for muxed ADC sampling, true-RMS V/I, active/
apparent/reactive power, and power factor) across resistive, inductive, and
capacitive test loads to verify <2% calibration error under 12-bit SAR ADC
quantization and modest sensor noise.
"""

from __future__ import annotations

import math
import random
from dataclasses import dataclass
from typing import List


@dataclass(frozen=True)
class MetrologyResult:
    v_rms: float
    i_rms: float
    active_power_w: float
    apparent_power_va: float
    reactive_power_var: float
    power_factor: float


@dataclass(frozen=True)
class LoadCase:
    name: str
    v_rms_true: float
    i_rms_true: float
    power_factor_true: float
    harmonic_3rd_ratio: float = 0.0


@dataclass(frozen=True)
class ErrorReport:
    case: LoadCase
    measured: MetrologyResult
    v_err_pct: float
    i_err_pct: float
    p_err_pct: float
    pf_abs_err: float

    @property
    def passed(self) -> bool:
        return (
            abs(self.v_err_pct) < 2.0
            and abs(self.i_err_pct) < 2.0
            and abs(self.p_err_pct) < 2.0
            and self.pf_abs_err < 0.02
        )


def compute_metrology(
    v_counts: List[int],
    i_counts: List[int],
    voltage_cal: float = 234.5,
    current_cal: float = 30.0,
    phase_cal: float = 1.0,
    v_ref: float = 3.3,
    max_counts: int = 4095,
    noise_floor_a: float = 0.03,
) -> MetrologyResult:
    n = len(v_counts)
    scale = v_ref / float(max_counts)
    v_volts = [c * scale for c in v_counts]
    i_volts = [c * scale for c in i_counts]

    v_dc = sum(v_volts) / n
    i_dc = sum(i_volts) / n

    v_sq = 0.0
    i_sq = 0.0
    p_sum = 0.0
    v_prev = v_volts[0] - v_dc

    for idx in range(n):
        v_curr = v_volts[idx] - v_dc
        i_curr = i_volts[idx] - i_dc
        v_shifted = v_curr if idx == 0 else (v_prev + phase_cal * (v_curr - v_prev))
        v_sq += v_curr * v_curr
        i_sq += i_curr * i_curr
        p_sum += v_shifted * i_curr
        v_prev = v_curr

    v_rms = math.sqrt(v_sq / n) * voltage_cal
    i_rms = math.sqrt(i_sq / n) * current_cal
    if i_rms < noise_floor_a:
        i_rms = 0.0

    apparent = v_rms * i_rms
    active_raw = (p_sum / n) * voltage_cal * current_cal

    if i_rms > 0.0 and apparent >= 1.0:
        active = max(-apparent, min(apparent, active_raw))
        pf = max(-1.0, min(1.0, active / apparent))
        reactive = math.sqrt(max(0.0, apparent * apparent - active * active))
    else:
        active = 0.0
        pf = 0.0
        reactive = 0.0

    return MetrologyResult(
        v_rms=v_rms,
        i_rms=i_rms,
        active_power_w=active,
        apparent_power_va=apparent,
        reactive_power_var=reactive,
        power_factor=pf,
    )


def synthesize_adc_window(
    case: LoadCase,
    mains_hz: float = 50.0,
    sample_count: int = 400,
    sample_interval_us: float = 500.0,
    mux_delay_us: float = 50.0,
    voltage_cal: float = 234.5,
    current_cal: float = 30.0,
    dc_bias_v: float = 1.65,
    v_ref: float = 3.3,
    adc_noise_lsb: float = 2.0,
    seed: int = 42,
) -> tuple[List[int], List[int]]:
    rng = random.Random(seed)
    omega = 2.0 * math.pi * mains_hz
    phi = math.acos(max(-1.0, min(1.0, case.power_factor_true)))
    dt = sample_interval_us * 1e-6
    delay = mux_delay_us * 1e-6

    v_peak_adc = (case.v_rms_true * math.sqrt(2.0)) / voltage_cal
    h3 = case.harmonic_3rd_ratio
    # Normalize fundamental amplitude so total true-RMS current equals i_rms_true
    i_fund_rms = case.i_rms_true / math.sqrt(1.0 + h3 * h3)
    i_peak_adc = (i_fund_rms * math.sqrt(2.0)) / current_cal

    v_counts: List[int] = []
    i_counts: List[int] = []

    for n in range(sample_count):
        t_v = n * dt
        t_i = t_v + delay
        v_sig = dc_bias_v + v_peak_adc * math.sin(omega * t_v)
        i_sig = dc_bias_v + i_peak_adc * (
            math.sin(omega * t_i - phi) + h3 * math.sin(3.0 * (omega * t_i - phi))
        )
        vc = int(round((v_sig / v_ref) * 4095.0 + rng.gauss(0.0, adc_noise_lsb)))
        ic = int(round((i_sig / v_ref) * 4095.0 + rng.gauss(0.0, adc_noise_lsb)))
        v_counts.append(max(0, min(4095, vc)))
        i_counts.append(max(0, min(4095, ic)))

    return v_counts, i_counts


def default_test_cases() -> List[LoadCase]:
    return [
        LoadCase("Resistive Heater (10 A, PF 1.00)", 230.0, 10.0, 1.00),
        LoadCase("Desktop PSU (2.2 A, PF 0.92)", 230.0, 2.2, 0.92, harmonic_3rd_ratio=0.18),
        LoadCase("Induction Fan (1.5 A, PF 0.72)", 230.0, 1.5, 0.72),
        LoadCase("Compressor Motor (6.5 A, PF 0.80)", 228.0, 6.5, 0.80),
        LoadCase("Light LED Load (0.45 A, PF 0.88)", 232.0, 0.45, 0.88, harmonic_3rd_ratio=0.15),
    ]


def run_calibration_suite(
    mux_delay_us: float = 50.0,
    sample_interval_us: float = 500.0,
) -> List[ErrorReport]:
    # Exact linear interpolation factor matching mux delay between V and I reads:
    # t_i = t_v + mux_delay_us -> shift V forward by (mux_delay_us / sample_interval_us)
    phase_cal = 1.0 + (mux_delay_us / sample_interval_us)
    reports: List[ErrorReport] = []

    for idx, case in enumerate(default_test_cases()):
        vc, ic = synthesize_adc_window(
            case,
            sample_interval_us=sample_interval_us,
            mux_delay_us=mux_delay_us,
            seed=100 + idx,
        )
        meas = compute_metrology(vc, ic, phase_cal=phase_cal)
        # Against a pure sinusoidal mains voltage, only the fundamental current contributes
        # to real power, so true PF = cos(phi) / sqrt(1 + h3^2).
        distortion_factor = 1.0 / math.sqrt(1.0 + case.harmonic_3rd_ratio ** 2)
        pf_effective_true = case.power_factor_true * distortion_factor
        p_true = case.v_rms_true * case.i_rms_true * pf_effective_true
        v_err = ((meas.v_rms - case.v_rms_true) / case.v_rms_true) * 100.0
        i_err = ((meas.i_rms - case.i_rms_true) / case.i_rms_true) * 100.0
        p_err = ((meas.active_power_w - p_true) / p_true) * 100.0
        pf_err = abs(meas.power_factor - pf_effective_true)
        reports.append(
            ErrorReport(
                case=case,
                measured=meas,
                v_err_pct=v_err,
                i_err_pct=i_err,
                p_err_pct=p_err,
                pf_abs_err=pf_err,
            )
        )
    return reports


def main() -> int:
    reports = run_calibration_suite()
    print("=== ESP32 Smart Energy Monitor — Simulated Calibration Check (<2% target) ===")
    print(f"{'Load Case':<36} {'V err%':>8} {'I err%':>8} {'P err%':>8} {'PF err':>8} {'Status':>8}")
    print("-" * 82)
    all_ok = True
    for r in reports:
        status = "PASS" if r.passed else "FAIL"
        all_ok = all_ok and r.passed
        print(
            f"{r.case.name:<36} {r.v_err_pct:>+7.2f}% {r.i_err_pct:>+7.2f}% "
            f"{r.p_err_pct:>+7.2f}% {r.pf_abs_err:>8.4f} {status:>8}"
        )
    max_p_err = max(abs(r.p_err_pct) for r in reports)
    print("-" * 82)
    print(f"Max absolute power error across suite: {max_p_err:.2f}%")
    return 0 if all_ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
