"""Hardware-free telemetry simulator matching the ESP32 MQTT JSON contract.

Can either yield frames in-process for `energy_dashboard.py --simulate` or
publish live JSON messages to a local Mosquitto broker via `--publish`.
"""

from __future__ import annotations

import argparse
import json
import math
import random
import time
from typing import Iterator

DEFAULT_TOPIC = "energy/esp32-energy-01/telemetry"


def generate_telemetry_stream(
    device_id: str = "esp32-energy-01",
    firmware_version: str = "1.2.0",
    seed: int = 7,
) -> Iterator[dict]:
    """Yield realistic smart energy telemetry frames cycling through idle and load."""
    rng = random.Random(seed)
    seq = 0
    uptime_s = 0
    energy_wh = 12.40
    battery_v = 4.08
    idle_streak = 0

    while True:
        seq += 1
        phase = seq % 24
        if phase < 8:
            # Steady idle standby load
            target_i = 0.08 + rng.uniform(-0.01, 0.015)
            target_pf = 0.65
            idle_streak += 1
            if idle_streak >= 3:
                state = "IDLE_SLEEP"
                dt_s = 30
                wake = "RTC_TIMER"
            else:
                state = "ACTIVE"
                dt_s = 5
                wake = "RTC_TIMER"
        elif phase == 8:
            # Sudden load onset triggers LM393 EXT0 interrupt wake
            target_i = 4.2 + rng.uniform(-0.15, 0.20)
            target_pf = 0.94
            idle_streak = 0
            state = "ACTIVE"
            dt_s = 5
            wake = "EXT0_LOAD"
        elif phase < 18:
            # Active appliance / inductive motor run
            target_i = 3.8 + 0.9 * math.sin(phase * 0.6) + rng.uniform(-0.1, 0.1)
            target_pf = 0.86 + rng.uniform(-0.03, 0.04)
            idle_streak = 0
            state = "OTA_WINDOW" if phase == 17 else "ACTIVE"
            dt_s = 5
            wake = "RTC_TIMER"
        else:
            # Cooling down back toward standby
            target_i = 0.65 + rng.uniform(-0.05, 0.05)
            target_pf = 0.82
            idle_streak = 0
            state = "ACTIVE"
            dt_s = 5
            wake = "RTC_TIMER"

        v_rms = round(230.0 + rng.uniform(-1.8, 1.8), 2)
        i_rms = round(max(0.0, target_i), 3)
        pf = round(max(-1.0, min(1.0, target_pf)), 3)
        apparent = v_rms * i_rms
        active = apparent * pf
        reactive = math.sqrt(max(0.0, apparent * apparent - active * active))
        energy_wh += active * (dt_s / 3600.0)
        battery_v = max(3.30, battery_v - (0.00025 if state == "IDLE_SLEEP" else 0.0007))
        soc = max(0.0, min(100.0, ((battery_v - 3.20) / (4.20 - 3.20)) * 100.0))
        uptime_s += dt_s

        yield {
            "id": device_id,
            "fw": firmware_version,
            "seq": seq,
            "up": uptime_s,
            "v": v_rms,
            "i": i_rms,
            "p": round(active, 2),
            "s": round(apparent, 2),
            "q": round(reactive, 2),
            "pf": pf,
            "wh": round(energy_wh, 3),
            "vb": round(battery_v, 2),
            "soc": round(soc, 1),
            "st": state,
            "wk": wake,
            "rssi": int(rng.uniform(-68, -52)),
        }


def main() -> int:
    parser = argparse.ArgumentParser(description="ESP32 Smart Energy MQTT Telemetry Simulator")
    parser.add_argument("--broker", default="127.0.0.1", help="Local MQTT broker host")
    parser.add_argument("--port", type=int, default=1883, help="MQTT broker port")
    parser.add_argument("--topic", default=DEFAULT_TOPIC, help="Publish topic")
    parser.add_argument("--interval", type=float, default=1.0, help="Seconds between simulated frames")
    parser.add_argument("--count", type=int, default=10, help="Number of messages (0 = infinite)")
    parser.add_argument("--publish", action="store_true", help="Publish to MQTT broker instead of stdout")
    args = parser.parse_args()

    client = None
    if args.publish:
        import paho.mqtt.client as mqtt

        client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="energy-simulator")
        client.connect(args.broker, args.port, keepalive=30)
        client.loop_start()

    stream = generate_telemetry_stream()
    sent = 0
    try:
        while args.count == 0 or sent < args.count:
            payload = json.dumps(next(stream), separators=(",", ":"))
            if client is not None:
                client.publish(args.topic, payload, qos=0, retain=False)
            print(payload)
            sent += 1
            if args.count == 0 or sent < args.count:
                time.sleep(max(0.0, args.interval))
    except KeyboardInterrupt:
        pass
    finally:
        if client is not None:
            client.loop_stop()
            client.disconnect()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
