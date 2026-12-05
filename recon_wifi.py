#!/usr/bin/env python3
"""
recon_wifi.py — PASSIVE Wi-Fi recon from the ESP32's vantage point near the panel.

You said the panel is NOT on Wi-Fi. This verifies that claim and checks for a
common weak spot: a panel left in Wi-Fi setup / provisioning mode broadcasts
its own open access point (Qolsys/ADT setup SSIDs look like "IQPanel...",
"QOLSYS...", "ADT..."). An open setup AP is a doorway to reconfigure the panel.

It drives the SharkOS Wi-Fi sniffer (listens only; no deauth, no association).
Results arrive as protobuf RadioSignal frames: module=WIFI, extra=SSID,
payload=security, frequency=channel center, rssi in dBm.

    python recon_wifi.py
    python recon_wifi.py --rounds 3
"""
from __future__ import annotations

import argparse
import asyncio

from sharkos_client import SharkOSClient
from shark_proto import FrameReassembler

# Panel/provisioning SSIDs are specific. Keep these tight: generic words like
# "setup" match consumer routers (e.g. "SpectrumSetup-XX") and cause false alarms.
AP_HINTS = ("iqpanel", "iqwifi", "qolsys", "powerg", "adtcommand",
            "adtpanel", "adt_", "adt-")

WIFI_MODULE = 4


def freq_to_channel(mhz: float) -> int:
    if 2412 <= mhz <= 2484:
        return 14 if int(mhz) == 2484 else (int(round((mhz - 2412) / 5)) + 1)
    if 5000 <= mhz <= 5900:
        return int(round((mhz - 5000) / 5))
    return 0


async def recon(args) -> None:
    reasm = FrameReassembler()
    networks: dict[str, dict] = {}

    def on_notify(note):
        if not note.data:
            return
        for s in reasm.feed(note.data):
            if s.module != WIFI_MODULE:
                continue
            ssid = s.extra or "(hidden)"
            sec = s.payload.decode("utf-8", errors="replace")
            key = f"{ssid}|{int(s.frequency_mhz)}"
            prev = networks.get(key)
            if prev is None or s.rssi > prev["rssi"]:
                networks[key] = {"ssid": ssid, "rssi": s.rssi, "security": sec,
                                 "channel": freq_to_channel(s.frequency_mhz)}

    async with SharkOSClient(name=args.name, address=args.address,
                             on_notify=on_notify, verbose=False) as dev:
        print("\n=== WI-FI SCAN via ESP32 (passive) ===")
        # The sniffer runs an async scan (~5s) then reports on its next tick.
        for r in range(args.rounds):
            print(f"  round {r+1}/{args.rounds} ...", flush=True)
            await dev.send("wifi.sniffer.start")
            await dev.collect(duration=13.0)
            await dev.send("wifi.sniffer.stop")
            await dev.collect(duration=0.5)

    print(f"\n  {len(networks)} network(s) seen:")
    flagged = []
    for n in sorted(networks.values(), key=lambda x: x["rssi"], reverse=True):
        hint = ""
        if any(h in n["ssid"].lower() for h in AP_HINTS):
            hint = "  <-- PANEL-LIKE AP"
            flagged.append(n)
        print(f"  {n['rssi']:>4} dBm  ch{n['channel']:>3}  {n['security']:8}  "
              f"{n['ssid']}{hint}")

    print("\n=== FINDINGS ===")
    if flagged:
        print("  ⚠  A panel-like Wi-Fi AP is broadcasting. If the panel is in")
        print("     setup/provisioning mode or left an open AP up, anyone nearby")
        print("     can try to reach its setup interface. Finish/close Wi-Fi setup")
        print("     on the panel, or confirm this AP is something else.")
    else:
        print("  ✓  No panel-like access point is broadcasting. Consistent with")
        print("     the panel not being in Wi-Fi setup mode.")
    print("  Note: a panel operating as a normal Wi-Fi *client* won't appear as")
    print("  an SSID here; that's expected. This only detects it broadcasting an AP.")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description="Passive Wi-Fi recon near the panel")
    p.add_argument("--rounds", type=int, default=2)
    p.add_argument("--name", default="SharkOS")
    p.add_argument("--address", default=None)
    asyncio.run(recon(p.parse_args()))
