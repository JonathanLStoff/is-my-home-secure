#!/usr/bin/env python3
"""
recon_ble.py — PASSIVE Bluetooth LE recon of the panel.

Qolsys IQ / ADT Command panels can offer "Bluetooth disarm": a paired phone
disarms the panel when it comes in range. That is a wireless path into the
alarm, so it's worth checking:
  - Does the panel advertise a connectable BLE interface?
  - Does it expose GATT services without requiring bonding/pairing?
  - Is "Bluetooth disarm" enabled (a proximity-only disarm is weaker than a code)?

This scans from the Mac's own Bluetooth (most capable for GATT enumeration).
It only reads advertisements and, with --enumerate, lists services on a device
you point it at. It does not pair, write, or disarm anything.

    python recon_ble.py                       # scan & list nearby BLE devices
    python recon_ble.py --enumerate <ADDR>    # list GATT services of one device
    python recon_ble.py --via-device          # also scan from the ESP32's vantage
"""
from __future__ import annotations

import argparse
import asyncio

from bleak import BleakClient, BleakScanner

# Vendor/name hints for Qolsys/ADT/Johnson Controls panels & peripherals.
PANEL_HINTS = ("iqpanel", "qolsys", "johnson", "adt", "powerg", "command")


async def scan(seconds: float) -> None:
    print(f"\n=== BLE SCAN (Mac, passive, {seconds:.0f}s) ===")
    devices = await BleakScanner.discover(timeout=seconds, return_adv=True)
    rows = []
    for addr, (dev, adv) in devices.items():
        name = (dev.name or adv.local_name or "").strip()
        rows.append((adv.rssi if adv.rssi is not None else -200, addr, name,
                     list(adv.service_uuids or []), adv.manufacturer_data))
    rows.sort(reverse=True)
    if not rows:
        print("  No BLE advertisements seen.")
        return
    print(f"  {'RSSI':>5}  {'ADDRESS':37}  NAME / hints")
    for rssi, addr, name, svcs, manuf in rows:
        hint = ""
        hay = (name + " " + " ".join(svcs)).lower()
        if any(h in hay for h in PANEL_HINTS):
            hint = "  <-- POSSIBLE PANEL / alarm peripheral"
        mfg = ""
        if manuf:
            cid = next(iter(manuf))
            mfg = f" mfg=0x{cid:04x}"
        print(f"  {rssi:5d}  {addr:37}  {name or '(no name)'}{mfg}{hint}")
    print("\n  If a panel candidate appears, enumerate it (reads only):")
    print("     python recon_ble.py --enumerate <ADDRESS>")


async def enumerate_gatt(addr: str) -> None:
    print(f"\n=== GATT ENUMERATION of {addr} (read-only) ===")
    print("  Connecting (no pairing requested)...")
    try:
        async with BleakClient(addr, timeout=20.0) as client:
            print(f"  connected={client.is_connected}")
            svcs = client.services
            exposed = 0
            for s in svcs:
                print(f"\n  service {s.uuid}  ({s.description})")
                for c in s.characteristics:
                    exposed += 1
                    props = ",".join(c.properties)
                    print(f"    char {c.uuid}  [{props}]")
            print(f"\n  {exposed} characteristic(s) readable WITHOUT bonding.")
            if exposed:
                print("  ⚠  A device that exposes its GATT table to an unbonded,")
                print("     unauthenticated client has a larger attack surface.")
                print("     For an alarm panel, confirm that any disarm/control")
                print("     characteristic requires bonding + authentication, and")
                print("     that 'Bluetooth disarm' is disabled unless you need it.")
    except Exception as e:
        print(f"  Could not enumerate: {e}")
        print("  A refusal to connect/enumerate without bonding is the GOOD outcome.")


async def scan_via_device(seconds: float) -> None:
    from sharkos_client import SharkOSClient
    from shark_proto import FrameReassembler
    print(f"\n=== BLE SCAN via ESP32 (vantage point near panel) ===")
    reasm = FrameReassembler()
    found: list[dict] = []
    BT_MODULE = 5

    def on_notify(note):
        # Results may arrive as JSON {"Devices":[...]} or as protobuf frames.
        if note.json and "Devices" in note.json:
            found.extend(note.json["Devices"])
        if note.data:
            for s in reasm.feed(note.data):
                if s.module == BT_MODULE:
                    found.append({"name": s.extra, "addr": s.payload.hex(),
                                  "rssi": s.rssi, "manuf": ""})

    async with SharkOSClient(on_notify=on_notify, verbose=False) as dev:
        await dev.send("ble.scan.start")
        await dev.collect(duration=seconds + 2)
        await dev.send("ble.scan.stop")
        await dev.collect(duration=1)
    if not found:
        print("  (device reported no BLE devices)")
    for d in found:
        name = d.get("name") or "(no name)"
        hay = (name + " " + str(d.get("manuf", ""))).lower()
        hint = "  <-- POSSIBLE PANEL" if any(h in hay for h in PANEL_HINTS) else ""
        print(f"  {str(d.get('rssi','?')):>5}  {str(d.get('addr','?')):37}  {name}{hint}")


async def main(args) -> None:
    if args.enumerate:
        await enumerate_gatt(args.enumerate)
    else:
        await scan(args.seconds)
        if args.via_device:
            await scan_via_device(args.seconds)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description="Passive BLE recon of the panel")
    p.add_argument("--seconds", type=float, default=8.0)
    p.add_argument("--enumerate", default=None, metavar="ADDR",
                   help="list GATT services of one device (read-only)")
    p.add_argument("--via-device", action="store_true",
                   help="also scan from the ESP32's location")
    asyncio.run(main(p.parse_args()))
