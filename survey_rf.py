#!/usr/bin/env python3
"""
survey_rf.py — PASSIVE sub-GHz energy survey of your alarm's RF environment.

This only *listens*. It drives the SharkOS CC1101 across the frequency bands an
ADT Command / Qolsys panel and its sensors can use, records the received signal
strength at each step, and reports where energy is present.

Why this matters for the assessment
------------------------------------
The Command 7" normally uses PowerG sensors in the 902-928 MHz band
(frequency-hopping + AES-128 + jam detection) — strong, and not replayable.
The risk is *legacy* sensors on a single fixed sub-band:
    319.5 MHz  GE / Interlogix        (Qolsys legacy daughtercard)
    345.0 MHz  Honeywell 5800         (Qolsys legacy daughtercard)
    433.92 MHz DSC                    (Qolsys legacy daughtercard)
    315.0 MHz  common key fobs / misc
Energy on a legacy band is your cue to run capture_sensor.py there and check
whether those sensors are fixed-code (replay-vulnerable).

Run with the panel idle first (baseline), then re-run while you open/close a
door a few times to see which band lights up.

    python survey_rf.py --dwell 4
    python survey_rf.py --bands 345,433.92 --dwell 6
"""
from __future__ import annotations

import argparse
import asyncio
import json
import os
import statistics
import time
from dataclasses import dataclass

from sharkos_client import SharkOSClient
from shark_proto import FrameReassembler, RadioSignal

RESULTS_DIR = os.path.join(os.path.dirname(__file__), "results")

# (label, bottom_mhz, top_mhz, modulation, note)
DEFAULT_BANDS = [
    ("315 fobs",      314.5, 315.5, "ASK",   "key fobs / misc remotes"),
    ("319.5 GE",      319.0, 320.0, "ASK",   "GE/Interlogix legacy sensors"),
    ("345 Honeywell", 344.5, 345.5, "ASK",   "Honeywell 5800 legacy sensors"),
    ("390 GE",        389.5, 390.5, "ASK",   "GE legacy fobs"),
    ("433.92 DSC",    433.0, 434.5, "ASK",   "DSC legacy sensors / generic ISM"),
    ("868 EU",        868.0, 868.6, "2-FSK", "EU band (unlikely in US)"),
    ("902-928 PowerG", 902.0, 928.0, "2-FSK", "PowerG sensors + Z-Wave (908.42)"),
]


@dataclass
class BandResult:
    label: str
    bottom_mhz: float
    top_mhz: float
    modulation: str
    note: str
    samples: int = 0
    noise_floor: float = 0.0   # median rssi
    peak_rssi: int = -200
    peak_freq: float = 0.0
    elevated: bool = False

    def to_dict(self) -> dict:
        return self.__dict__


def parse_bands(spec: str | None) -> list[tuple]:
    if not spec:
        return DEFAULT_BANDS
    wanted = [s.strip() for s in spec.split(",") if s.strip()]
    chosen = []
    for w in wanted:
        # match by label prefix or by a center frequency
        matched = [b for b in DEFAULT_BANDS if b[0].startswith(w)]
        if matched:
            chosen.extend(matched)
            continue
        try:
            f = float(w)
            chosen.append((f"{f} MHz", f - 0.5, f + 0.5, "ASK", "user-specified"))
        except ValueError:
            print(f"  (skipping unknown band '{w}')")
    return chosen or DEFAULT_BANDS


async def survey(args) -> None:
    reasm = FrameReassembler()
    signals: list[RadioSignal] = []

    def on_notify(note):
        if note.data:
            signals.extend(reasm.feed(note.data))

    async with SharkOSClient(name=args.name, address=args.address,
                             on_notify=on_notify, verbose=args.verbose) as dev:
        # health check
        await dev.send("device.status")
        await dev.collect(duration=1.5)
        print("\n=== PASSIVE RF SURVEY (receive only) ===")
        print(f"dwell per band: {args.dwell}s   (listening, transmitting nothing)\n")

        bands = parse_bands(args.bands)
        results: list[BandResult] = []

        for label, bot, top, mod, note in bands:
            br = BandResult(label, bot, top, mod, note)
            signals.clear()

            print(f"[{label:14s}] {bot:.2f}-{top:.2f} MHz {mod:6s} listening...",
                  end="", flush=True)
            # subghz.read.start takes the band + modulation directly as params;
            # with no params the firmware falls back to 400-433 MHz defaults.
            await dev.send("subghz.read.start", {
                "bottom_frequency_mhz": bot,
                "top_frequency_mhz": top,
                "modulation": mod,
            })
            await dev.collect(duration=args.dwell)
            await dev.send("subghz.read.stop")
            await dev.collect(duration=0.4)

            rssis = [s.rssi for s in signals
                     if s.module in (0, 1) and -150 < s.rssi < 20]
            br.samples = len(rssis)
            if rssis:
                br.noise_floor = statistics.median(rssis)
                br.peak_rssi = max(rssis)
                peak = max((s for s in signals if s.rssi == br.peak_rssi),
                           key=lambda s: s.rssi, default=None)
                if peak:
                    br.peak_freq = round(peak.frequency_mhz, 3)
            print(f" samples={br.samples:4d} floor={br.noise_floor:6.1f} "
                  f"peak={br.peak_rssi:4d}dBm @ {br.peak_freq:.2f}MHz")
            results.append(br)

        # Flag bands whose peak sits clearly above their own noise floor.
        print("\n=== FINDINGS ===")
        for br in results:
            margin = br.peak_rssi - br.noise_floor
            br.elevated = br.samples > 0 and margin >= args.threshold
            legacy = br.label.split()[0] in ("315", "319.5", "345", "390", "433.92")
            if br.elevated and legacy:
                print(f"  ⚠  {br.label}: energy {margin:.0f} dB above floor "
                      f"(peak {br.peak_rssi} dBm @ {br.peak_freq} MHz).")
                print(f"     -> Possible LEGACY sensor traffic. Run:")
                print(f"        python capture_sensor.py --band {br.peak_freq} "
                      f"--mod {br.modulation}")
            elif br.elevated:
                print(f"  •  {br.label}: energy present ({margin:.0f} dB above "
                      f"floor @ {br.peak_freq} MHz) — expected for PowerG/Z-Wave.")
        if not any(b.elevated for b in results):
            print("  No bands rose clearly above their noise floor during this run.")
            print("  Re-run while physically tripping a door/window sensor.")

        os.makedirs(RESULTS_DIR, exist_ok=True)
        path = os.path.join(RESULTS_DIR, f"rf_survey_{int(time.time())}.json")
        with open(path, "w") as f:
            json.dump({"ts": time.time(), "dwell": args.dwell,
                       "threshold_db": args.threshold,
                       "bands": [b.to_dict() for b in results]}, f, indent=2)
        print(f"\nsaved: {path}")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description="Passive sub-GHz RF survey")
    p.add_argument("--name", default="SharkOS")
    p.add_argument("--address", default=None)
    p.add_argument("--bands", default=None,
                   help="comma list, e.g. '345,433.92' or label prefixes")
    p.add_argument("--dwell", type=float, default=4.0,
                   help="seconds to listen per band")
    p.add_argument("--threshold", type=float, default=10.0,
                   help="dB above noise floor to flag a band")
    p.add_argument("--verbose", action="store_true")
    asyncio.run(survey(p.parse_args()))
