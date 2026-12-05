#!/usr/bin/env python3
"""
replay_test.py — ACTIVE replay test against YOUR OWN panel.

   *** THIS SCRIPT TRANSMITS RADIO. READ BEFORE USING. ***

Purpose: if capture_sensor.py found a FIXED-CODE sensor/fob, this replays that
captured signal so you can watch your own panel react — proving (or disproving)
that the sensor is replay-vulnerable. It replays a short burst of a signal your
own sensor already emits, on that sensor's own frequency.

Use it ONLY when ALL of these are true:
  - The panel and sensors are YOURS and physically in front of you.
  - The system is in TEST / installer mode, or you are watching it live, so a
    real dispatch is not triggered. (Put the panel on test mode or call your
    monitoring company first if it is monitored.)
  - You transmit only brief bursts, only on your own sensor's frequency.

Legal note (not legal advice): transmitting on purpose is regulated by the FCC.
Replaying your own device's signal briefly, on your own property, to test your
own equipment is a narrow, defensible case. Broadband JAMMING is different and
is specifically illegal to operate under 47 U.S.C. 333 — this script does not
do that and this repo ships no jammer. See checklist.md for how to validate
jam-resistance the legal way.

    python replay_test.py --band 345.0 --mod ASK --data A1B2C3D4 \
           --repeat 5 --i-own-this-panel

What to watch on the panel:
  - If it registers the door as opened/closed from your replay  -> FIXED-CODE
    confirmed; that sensor can be spoofed. Replace it with an encrypted sensor.
  - If replaying a DISARM fob code disarms it                   -> serious;
    stop using that fob type, switch to code/encrypted disarm.
  - If nothing happens                                          -> the code is
    not blindly replayable (rolling/encrypted, or capture was imperfect).
"""
from __future__ import annotations

import argparse
import asyncio
import re
import sys

from sharkos_client import SharkOSClient


def confirm_gate(args) -> None:
    if not args.i_own_this_panel:
        sys.exit(
            "Refusing to transmit. Re-run with --i-own-this-panel only if the\n"
            "panel and sensors are yours, in front of you, and in test mode or\n"
            "watched live. This replays a signal on your sensor's frequency.")
    if not re.fullmatch(r"[0-9A-Fa-f]+", args.data) or len(args.data) % 2:
        sys.exit("--data must be an even-length hex string (from a capture).")


async def run(args) -> None:
    responses: list[str] = []

    def on_notify(note):
        if note.raw:
            responses.append(note.raw)

    async with SharkOSClient(name=args.name, address=args.address,
                             on_notify=on_notify, verbose=True) as dev:
        print("\n=== ACTIVE REPLAY TEST (transmits) ===")
        print(f"freq={args.band} MHz  mod={args.mod}  data={args.data}  "
              f"repeat={args.repeat}")
        print("Watch the panel now.\n")
        for i in range(args.repeat):
            print(f"  burst {i+1}/{args.repeat} ->")
            await dev.send("subghz.packet.send", {
                "frequency_mhz": args.band,
                "modulation": args.mod,
                "data": args.data,
            })
            await dev.collect(duration=args.gap)
        await dev.collect(duration=1.0)

    oks = [r for r in responses if "packet.send:ok" in r]
    fails = [r for r in responses if "tx_fail" in r or "init_fail" in r]
    print(f"\n  device reported: {len(oks)} ok, {len(fails)} failed transmit(s)")
    print("  Result is what the PANEL did — check its history/zone status now.")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description="Active replay test (your own panel)")
    p.add_argument("--band", type=float, required=True, help="center freq MHz")
    p.add_argument("--mod", default="ASK")
    p.add_argument("--data", required=True, help="hex payload from a capture")
    p.add_argument("--repeat", type=int, default=5)
    p.add_argument("--gap", type=float, default=1.5, help="seconds between bursts")
    p.add_argument("--i-own-this-panel", action="store_true",
                   help="required acknowledgement that this is your equipment")
    p.add_argument("--name", default="SharkOS")
    p.add_argument("--address", default=None)
    a = p.parse_args()
    confirm_gate(a)
    asyncio.run(run(a))
