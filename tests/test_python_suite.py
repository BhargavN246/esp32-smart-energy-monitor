"""Unit tests for calibration accuracy (<2%), battery runtime model, and dashboard."""

from __future__ import annotations

import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DASHBOARD_DIR = ROOT / "dashboard"
if str(DASHBOARD_DIR) not in sys.path:
    sys.path.insert(0, str(DASHBOARD_DIR))

import battery_model
import calibration_check
import energy_dashboard
import simulator


class CalibrationTests(unittest.TestCase):
    def test_all_load_cases_under_two_percent_error(self) -> None:
        reports = calibration_check.run_calibration_suite()
        self.assertGreaterEqual(len(reports), 5)
        for r in reports:
            self.assertLess(abs(r.v_err_pct), 2.0, f"V error exceeded 2% for {r.case.name}")
            self.assertLess(abs(r.i_err_pct), 2.0, f"I error exceeded 2% for {r.case.name}")
            self.assertLess(abs(r.p_err_pct), 2.0, f"P error exceeded 2% for {r.case.name}")
            self.assertLess(r.pf_abs_err, 0.02, f"PF error exceeded 0.02 for {r.case.name}")


class BatteryModelTests(unittest.TestCase):
    def test_idle_runtime_extension_exceeds_45_percent(self) -> None:
        _, _, cmp_main = battery_model.simulate_idle_comparison()
        self.assertGreaterEqual(cmp_main.runtime_gain_pct, 45.0)
        self.assertGreater(cmp_main.optimized_hours, cmp_main.baseline_hours)

        strict = battery_model.simulate_deep_sleep_only_baseline()
        self.assertGreaterEqual(strict.runtime_gain_pct, 45.0)
        self.assertGreater(strict.optimized_hours, strict.baseline_hours)


class TelemetryDashboardTests(unittest.TestCase):
    def test_simulator_matches_dashboard_parser(self) -> None:
        stream = simulator.generate_telemetry_stream(seed=12)
        seen_ext0 = False
        seen_idle_sleep = False
        for _ in range(30):
            frame = next(stream)
            raw = json.dumps(frame)
            parsed = energy_dashboard.parse_telemetry_message(raw)
            self.assertIsNotNone(parsed)
            assert parsed is not None
            line = energy_dashboard.format_frame_line(parsed)
            self.assertIn("esp32-energy-01", line)
            if parsed["wk"] == "EXT0_LOAD":
                seen_ext0 = True
            if parsed["st"] == "IDLE_SLEEP":
                seen_idle_sleep = True
        self.assertTrue(seen_ext0)
        self.assertTrue(seen_idle_sleep)

    def test_invalid_payloads_rejected(self) -> None:
        self.assertIsNone(energy_dashboard.parse_telemetry_message("{not json"))
        self.assertIsNone(energy_dashboard.parse_telemetry_message(json.dumps({"id": "x"})))
        self.assertIsNone(energy_dashboard.parse_telemetry_message("[]"))


if __name__ == "__main__":
    unittest.main()
