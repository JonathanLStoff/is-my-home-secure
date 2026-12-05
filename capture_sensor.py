#!/usr/bin/env python3
"""
capture_sensor.py — PASSIVE capture of a sensor/fob while you trigger it,
then classify whether it is fixed-code (replay-vulnerable) or rolling/encrypted.

Workflow
--------
1. Point it at the band survey_rf.py flagged (e.g. 345 or 433.92 MHz).
2. Run it, then physically trigger ONE sensor several times (open/close the
   door, or press the fob) while it listens.
3. It groups the captured frames and tells you:
     - FIXED-CODE  : the same payload repeats  -> replayable, weak. A captured
                     open signal can be replayed to mask an intrusion, or a
                     captured disarm fob can disarm the panel.
     - ROLLING/ENC : payloads differ every time -> replay-resistant, good.

    python capture_sensor.py --band 345.0 --mod ASK --seconds 25
    python capture_sensor.py --band 433.92 --mod ASK --label back-door

Honest limitation
-----------------
The CC1101 in packet mode gives an approximate capture of OOK/ASK sensor
frames, not a bit-perfect demodulation. Repeated identical captures are still
strong evidence of a fixed code. For rigorous decoding (PWM/Manchester, exact
bit timing, de-duplication) use rtl_433 with an RTL-SDR, or a Flipper Zero, on
the frequency this script identifies. PowerG (902-928) will NOT decode here by
design — it is hopping + AES-128; seeing no stable payload there is expected
and is a good sign, not a failed capture.
"""
from __future__ import annotations

import argparse
import asyncio
import json
import os
import time
from collections import Counter

from sharkos_client import SharkOSClient

RESULTS_DIR = os.path.join(os.path.dirname(__file__), "results")


async def capture(args) -> None:
    packets: list[dict] = []

    def on_notify(note):
        if note.json and "sniffer_packet" in note.json:
            sp = note.json["sniffer_packet"]
            if sp.get("data"):
                packets.append(sp)

    async with SharkOSClient(name=args.name, address=args.address,
                             on_notify=on_notify, verbose=False) as dev:
        bot = args.band - args.width / 2
        top = args.band + args.width / 2
        print("\n=== PASSIVE SENSOR CAPTURE (receive only) ===")
        print(f"band: {bot:.3f}-{top:.3f} MHz   mod: {args.mod}   "
              f"rssi>= {args.rssi}   listen: {args.seconds}s")
        print("\n>>> TRIGGER THE SENSOR NOW (open/close the door or press the fob")
        print("    several times, slowly). Transmitting nothing from this end.\n")

        await dev.send("subghz.record.start", {
            "bottom_frequency_mhz": bot,
            "top_frequency_mhz": top,
            "modulation": args.mod,
            "rssi_threshold": args.rssi,
        })

        start = time.time()
        last = 0
        while time.time() - start < args.seconds:
            await dev.collect(duration=1.0)
            if len(packets) != last:
                last = len(packets)
                print(f"  captured {last} frame(s)...", flush=True)
        await dev.send("subghz.record.stop")
        await dev.collect(duration=0.5)

    # ---- analysis ----
    print(f"\n=== ANALYSIS ===  {len(packets)} frame(s) captured")
    if not packets:
        print("  Nothing captured. Try: lower --rssi (e.g. -90), widen --width,")
        print("  confirm the band with survey_rf.py, or the sensor may be PowerG")
        print("  (902-928) which won't decode here (that's expected & good).")
        return

    # normalize payloads; ignore very short noise frames
    payloads = [p["data"].upper() for p in packets if len(p.get("data", "")) >= 4]
    counts = Counter(payloads)
    distinct = len(counts)
    total = len(payloads)
    print(f"  usable frames: {total}   distinct payloads: {distinct}")
    for data, n in counts.most_common(6):
        print(f"    x{n:3d}  {data}")

    verdict = "INCONCLUSIVE"
    if total >= 3 and distinct == 1:
        verdict = "FIXED-CODE"
    elif total >= 3 and distinct >= max(3, int(total * 0.7)):
        verdict = "ROLLING/ENCRYPTED"
    elif distinct <= 2 and total >= 4:
        verdict = "FIXED-CODE (likely)"

    print(f"\n  VERDICT: {verdict}")
    if "FIXED" in verdict:
        top_payload = counts.most_common(1)[0][0]
        print("  ⚠  This sensor/fob repeats the same code. It is replay-vulnerable.")
        print("     A burglar with a $30 radio can record and replay it.")
        print("     Mitigation: replace with an encrypted PowerG/encrypted sensor,")
        print("     and enable the panel's RF supervision so a jammed/removed")
        print("     sensor raises a trouble (see checklist.md).")
        print(f"\n     To CONFIRM on your own panel (transmits — read the warning):")
        print(f"       python replay_test.py --band {args.band} --mod {args.mod} \\")
        print(f"              --data {top_payload} --i-own-this-panel")
    elif "ROLLING" in verdict:
        print("  ✓  Codes change every transmission — replay attacks won't work.")
    else:
        print("  Not enough clean repeats to classify. Capture more triggers.")

    os.makedirs(RESULTS_DIR, exist_ok=True)
    label = args.label or f"{args.band}MHz"
    path = os.path.join(RESULTS_DIR, f"capture_{label}_{int(time.time())}.json")
    with open(path, "w") as f:
        json.dump({"ts": time.time(), "band_mhz": args.band, "mod": args.mod,
                   "verdict": verdict, "distinct": distinct, "total": total,
                   "payloads": dict(counts), "raw": packets}, f, indent=2)
    print(f"\nsaved: {path}")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description="Capture & classify one sensor/fob")
    p.add_argument("--band", type=float, required=True, help="center freq MHz")
    p.add_argument("--mod", default="ASK", help="ASK/OOK/2-FSK/GFSK")
    p.add_argument("--width", type=float, default=0.5, help="band width MHz")
    p.add_argument("--rssi", type=int, default=-80, help="rssi threshold (dBm)")
    p.add_argument("--seconds", type=float, default=25.0)
    p.add_argument("--label", default=None, help="name for the saved capture")
    p.add_argument("--name", default="SharkOS")
    p.add_argument("--address", default=None)
    asyncio.run(capture(p.parse_args()))
