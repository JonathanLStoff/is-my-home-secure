#!/usr/bin/env python3
"""
sharkos_client.py — Mac-side BLE transport to a SharkOS ESP32 device.

SharkOS accepts commands as JSON on a BLE *write* characteristic and streams
results back on a *notify* characteristic. This module wraps that so the
assessment scripts in this repo can drive the device without re-implementing
BLE each time.

Protocol (from SharkOS main/hardware-utils.ino + main/events.ino):
  Service : 4fafc201-1fbd-459e-8fcc-c5c9c331914b
  Cmd  (W): 2a73f2c0-1fbd-459e-8fcc-c5c9c331914c   <- write JSON here
  Status(N): 3a2743a1-1fbd-459e-8fcc-c5c9c331914d  <- notifications arrive here
  Menu (R): beb5483e-36ed-4688-b7f5-ea07361b26a8

Command frame:  {"command": "<key>", "params": {...}, "correlationId": "<id>"}
Plain-key frame also accepted: a bare command string.

This is a RECEIVE/OBSERVE transport. Nothing here transmits RF by itself;
the device only transmits when a script explicitly sends a tx/playback/send
command, and those scripts carry their own warnings and gates.
"""
from __future__ import annotations

import asyncio
import json
import time
import uuid
from dataclasses import dataclass, field
from typing import Awaitable, Callable, Optional

from bleak import BleakClient, BleakScanner
from bleak.backends.device import BLEDevice

SERVICE_UUID = "4fafc201-1fbd-459e-8fcc-c5c9c331914b"
CMD_CHAR_UUID = "2a73f2c0-1fbd-459e-8fcc-c5c9c331914c"
STATUS_CHAR_UUID = "3a2743a1-1fbd-459e-8fcc-c5c9c331914d"
MENU_CHAR_UUID = "beb5483e-36ed-4688-b7f5-ea07361b26a8"

DEFAULT_NAME = "SharkOS"


@dataclass
class Notification:
    ts: float
    data: bytes          # exact bytes from the characteristic (may be binary protobuf)
    raw: str             # best-effort utf-8 text view (lossy for binary frames)
    json: Optional[dict] = None


NotifyCallback = Callable[[Notification], None]


class SharkOSClient:
    """Async BLE client for a SharkOS device."""

    def __init__(self, name: str = DEFAULT_NAME, address: Optional[str] = None,
                 on_notify: Optional[NotifyCallback] = None, verbose: bool = True):
        self.name = name
        self.address = address
        self.verbose = verbose
        self._client: Optional[BleakClient] = None
        self._on_notify = on_notify
        self.notifications: list[Notification] = []
        self._queue: "asyncio.Queue[Notification]" = asyncio.Queue()

    # ---- connection -------------------------------------------------------
    async def find(self, timeout: float = 10.0) -> BLEDevice:
        if self.address:
            dev = await BleakScanner.find_device_by_address(self.address, timeout=timeout)
            if dev:
                return dev
        self._log(f"scanning for '{self.name}' (<= {timeout:.0f}s)...")
        dev = await BleakScanner.find_device_by_name(self.name, timeout=timeout)
        if not dev:
            # fall back: scan for the service UUID
            dev = await BleakScanner.find_device_by_filter(
                lambda d, ad: SERVICE_UUID.lower() in [s.lower() for s in (ad.service_uuids or [])],
                timeout=timeout,
            )
        if not dev:
            raise RuntimeError(
                f"No SharkOS device found (name='{self.name}'). "
                "Is it powered, advertising, and not already connected to the phone app?"
            )
        self._log(f"found {dev.name or '?'} @ {dev.address}")
        return dev

    async def __aenter__(self) -> "SharkOSClient":
        dev = await self.find()
        self._client = BleakClient(dev)
        await self._client.connect()
        self._log("connected; subscribing to status notifications")
        await self._client.start_notify(STATUS_CHAR_UUID, self._handle_notify)
        return self

    async def __aexit__(self, *exc) -> None:
        if self._client and self._client.is_connected:
            try:
                await self._client.stop_notify(STATUS_CHAR_UUID)
            except Exception:
                pass
            await self._client.disconnect()
            self._log("disconnected")

    # ---- notify handling --------------------------------------------------
    def _handle_notify(self, _char, data: bytearray) -> None:
        raw_bytes = bytes(data)
        raw = raw_bytes.decode("utf-8", errors="replace").strip()
        parsed = None
        try:
            parsed = json.loads(raw)
        except Exception:
            parsed = None
        note = Notification(ts=time.time(), data=raw_bytes, raw=raw, json=parsed)
        self.notifications.append(note)
        try:
            self._queue.put_nowait(note)
        except Exception:
            pass
        if self._on_notify:
            self._on_notify(note)
        elif self.verbose:
            self._log(f"<< {raw}")

    # ---- commands ---------------------------------------------------------
    async def send(self, command: str, params: Optional[dict] = None,
                   correlation_id: Optional[str] = None) -> str:
        if not self._client or not self._client.is_connected:
            raise RuntimeError("not connected")
        cid = correlation_id or uuid.uuid4().hex[:8]
        frame = {"command": command, "correlationId": cid}
        if params:
            frame["params"] = params
        payload = json.dumps(frame).encode("utf-8")
        self._log(f">> {frame}")
        await self._client.write_gatt_char(CMD_CHAR_UUID, payload, response=False)
        return cid

    async def collect(self, duration: float,
                      predicate: Optional[Callable[[Notification], bool]] = None
                      ) -> list[Notification]:
        """Collect notifications for `duration` seconds (or until predicate True)."""
        out: list[Notification] = []
        deadline = time.time() + duration
        while True:
            remaining = deadline - time.time()
            if remaining <= 0:
                break
            try:
                note = await asyncio.wait_for(self._queue.get(), timeout=remaining)
            except asyncio.TimeoutError:
                break
            out.append(note)
            if predicate and predicate(note):
                break
        return out

    async def read_menu(self) -> str:
        if not self._client:
            raise RuntimeError("not connected")
        data = await self._client.read_gatt_char(MENU_CHAR_UUID)
        return bytes(data).decode("utf-8", errors="replace")

    def _log(self, msg: str) -> None:
        if self.verbose:
            print(f"[sharkos] {msg}", flush=True)


# ---- tiny CLI for smoke-testing the link ---------------------------------
async def _demo(args) -> None:
    async with SharkOSClient(name=args.name, address=args.address) as dev:
        print("[demo] menu:", (await dev.read_menu())[:200])
        await dev.send("device.status")
        await dev.collect(duration=args.seconds)
        print(f"[demo] got {len(dev.notifications)} notifications")


if __name__ == "__main__":
    import argparse

    p = argparse.ArgumentParser(description="SharkOS BLE smoke test")
    p.add_argument("--name", default=DEFAULT_NAME)
    p.add_argument("--address", default=None, help="BLE MAC/UUID to skip name scan")
    p.add_argument("--seconds", type=float, default=5.0)
    asyncio.run(_demo(p.parse_args()))
