"""Lightweight local MQTT energy dashboard (CLI + live Matplotlib mode).

Subscribes to the ESP32 telemetry topic (`energy/esp32-energy-01/telemetry`)
or runs fully offline using `--simulate`.
"""

from __future__ import annotations

import argparse
import csv
import json
import sys
import time
from collections import deque
from pathlib import Path
from typing import Optional

from simulator import DEFAULT_TOPIC, generate_telemetry_stream

REQUIRED_KEYS = ("id", "seq", "v", "i", "p", "pf", "wh", "vb", "st", "wk")


def parse_telemetry_message(raw_payload: str) -> Optional[dict]:
    """Validate and parse a JSON telemetry frame emitted by the ESP32 node."""
    try:
        data = json.loads(raw_payload)
    except (json.JSONDecodeError, TypeError):
        return None
    if not isinstance(data, dict):
        return None
    if any(k not in data for k in REQUIRED_KEYS):
        return None
    return data


def format_frame_line(frame: dict) -> str:
    return (
        f"[#{frame['seq']:04d}] {frame['id']} | "
        f"V={frame['v']:6.2f}V  I={frame['i']:5.3f}A  "
        f"P={frame['p']:7.2f}W  PF={frame['pf']:5.3f}  "
        f"E={frame['wh']:7.3f}Wh | "
        f"Bat={frame['vb']:4.2f}V ({frame.get('soc', 0.0):5.1f}%) | "
        f"{frame['st']:<10} ({frame['wk']})"
    )


def run_cli(args: argparse.Namespace) -> int:
    csv_file = None
    csv_writer = None
    if args.csv_out:
        out_path = Path(args.csv_out)
        out_path.parent.mkdir(parents=True, exist_ok=True)
        csv_file = out_path.open("w", newline="", encoding="utf-8")
        csv_writer = csv.writer(csv_file)
        csv_writer.writerow(
            ["seq", "uptime_s", "v_rms", "i_rms", "active_w", "apparent_va", "pf", "energy_wh", "v_bat", "soc", "state", "wake", "rssi"]
        )

    def handle_frame(frame: dict) -> None:
        print(format_frame_line(frame))
        if csv_writer is not None:
            csv_writer.writerow(
                [
                    frame["seq"],
                    frame.get("up", 0),
                    frame["v"],
                    frame["i"],
                    frame["p"],
                    frame.get("s", frame["v"] * frame["i"]),
                    frame["pf"],
                    frame["wh"],
                    frame["vb"],
                    frame.get("soc", 0.0),
                    frame["st"],
                    frame["wk"],
                    frame.get("rssi", 0),
                ]
            )

    try:
        if args.simulate:
            stream = generate_telemetry_stream()
            for idx in range(args.count):
                handle_frame(next(stream))
                if idx + 1 < args.count and args.interval > 0:
                    time.sleep(args.interval)
            return 0

        import paho.mqtt.client as mqtt

        received = 0

        def on_message(_client, _userdata, msg) -> None:
            nonlocal received
            parsed = parse_telemetry_message(msg.payload.decode("utf-8", errors="replace"))
            if parsed is not None:
                handle_frame(parsed)
                received += 1

        client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="energy-dashboard-cli")
        client.on_message = on_message
        if args.username:
            client.username_pw_set(args.username, args.password)
        client.connect(args.broker, args.port, keepalive=60)
        client.subscribe(args.topic)
        print(f"Listening on mqtt://{args.broker}:{args.port}/{args.topic} ...")
        client.loop_start()
        try:
            while args.count == 0 or received < args.count:
                time.sleep(0.1)
        except KeyboardInterrupt:
            pass
        finally:
            client.loop_stop()
            client.disconnect()
        return 0
    finally:
        if csv_file is not None:
            csv_file.close()


def run_gui(args: argparse.Namespace) -> int:
    import matplotlib.pyplot as plt
    from matplotlib.animation import FuncAnimation

    window = 60
    xs: deque[int] = deque(maxlen=window)
    ps: deque[float] = deque(maxlen=window)
    is_: deque[float] = deque(maxlen=window)
    pfs: deque[float] = deque(maxlen=window)
    vs: deque[float] = deque(maxlen=window)
    pending: deque[dict] = deque(maxlen=200)

    sim_stream = generate_telemetry_stream() if args.simulate else None
    client = None

    if not args.simulate:
        import paho.mqtt.client as mqtt

        def on_message(_c, _u, msg) -> None:
            parsed = parse_telemetry_message(msg.payload.decode("utf-8", errors="replace"))
            if parsed is not None:
                pending.append(parsed)

        client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="energy-dashboard-gui")
        client.on_message = on_message
        if args.username:
            client.username_pw_set(args.username, args.password)
        client.connect(args.broker, args.port, keepalive=60)
        client.subscribe(args.topic)
        client.loop_start()

    fig, axes = plt.subplots(3, 1, figsize=(10, 7), sharex=True)
    fig.suptitle("ESP32 Smart Energy Monitor — Local MQTT Dashboard")
    line_p, = axes[0].plot([], [], color="#0ea5e9", linewidth=2, label="Active Power (W)")
    line_i, = axes[1].plot([], [], color="#f97316", linewidth=2, label="Current RMS (A)")
    line_pf, = axes[2].plot([], [], color="#22c55e", linewidth=2, label="Power Factor")
    axes[0].set_ylabel("Watts")
    axes[1].set_ylabel("Amps")
    axes[2].set_ylabel("PF")
    axes[2].set_xlabel("Sample Sequence")
    axes[2].set_ylim(0.0, 1.05)
    for ax in axes:
        ax.grid(True, alpha=0.3)
        ax.legend(loc="upper left")

    def update(_frame_num: int):
        if sim_stream is not None:
            pending.append(next(sim_stream))
        while pending:
            d = pending.popleft()
            xs.append(int(d["seq"]))
            ps.append(float(d["p"]))
            is_.append(float(d["i"]))
            pfs.append(float(d["pf"]))
            vs.append(float(d["v"]))
        if xs:
            x_list = list(xs)
            line_p.set_data(x_list, list(ps))
            line_i.set_data(x_list, list(is_))
            line_pf.set_data(x_list, list(pfs))
            axes[0].set_xlim(x_list[0], max(x_list[-1] + 1, x_list[0] + 10))
            axes[0].set_ylim(0, max(50.0, max(ps) * 1.15))
            axes[1].set_ylim(0, max(0.5, max(is_) * 1.2))
            axes[0].set_title(f"Latest Vrms={vs[-1]:.1f} V  |  P={ps[-1]:.1f} W  |  I={is_[-1]:.3f} A  |  PF={pfs[-1]:.3f}")
        return line_p, line_i, line_pf

    _anim = FuncAnimation(fig, update, interval=int(max(100, args.interval * 1000)), blit=False, cache_frame_data=False)
    try:
        plt.tight_layout()
        plt.show()
    finally:
        if client is not None:
            client.loop_stop()
            client.disconnect()
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="ESP32 Smart Energy Monitor MQTT Dashboard")
    parser.add_argument("--broker", default="127.0.0.1", help="Local MQTT broker host")
    parser.add_argument("--port", type=int, default=1883, help="MQTT broker port")
    parser.add_argument("--topic", default=DEFAULT_TOPIC, help="MQTT telemetry topic")
    parser.add_argument("--username", default="", help="Optional MQTT username")
    parser.add_argument("--password", default="", help="Optional MQTT password")
    parser.add_argument("--simulate", action="store_true", help="Run offline with simulated telemetry")
    parser.add_argument("--no-gui", action="store_true", help="Run headless terminal dashboard")
    parser.add_argument("--count", type=int, default=10, help="CLI sample limit (0 = infinite)")
    parser.add_argument("--interval", type=float, default=0.5, help="Seconds between simulated frames")
    parser.add_argument("--csv-out", default="", help="Optional CSV export path")
    args = parser.parse_args()

    if args.no_gui:
        return run_cli(args)
    return run_gui(args)


if __name__ == "__main__":
    sys.exit(main())
