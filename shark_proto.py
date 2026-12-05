#!/usr/bin/env python3
"""
shark_proto.py — decode SharkOS BLE/serial telemetry.

SharkOS sends two kinds of things on its status characteristic:

  1. JSON text          e.g. {"cc1101":{"primary":"connected",...}}, scan results,
                             or short status strings like "subghz.record:started".
  2. Binary protobuf     RadioSignal messages, framed as:
                             [0xAA 0x55][u16 little-endian length][protobuf bytes]
                         (see SharkOS main/hardware-utils.ino:send_protobuf_framed)

Over USB serial the same frames appear base64-encoded on lines "PROTO:<b64>".

RadioSignal proto3 schema (.proto in the SharkOS repo):
  1 timestamp_ms  uint64   (varint)
  2 module        enum     (varint)  0=CC1101_1 1=CC1101_2 2=LORA 3=NFC 4=WIFI 5=BT 6=IR
  3 frequency_mhz float    (fixed32)
  4 rssi          int32    (varint)
  5 payload       bytes    (len-delimited)
  6 extra         string   (len-delimited)

This module has no third-party protobuf dependency; it decodes the handful of
fields we care about directly.
"""
from __future__ import annotations

import base64
import struct
from dataclasses import dataclass, field
from typing import Iterator, Optional

FRAME_MAGIC = b"\xAA\x55"

MODULE_NAMES = {0: "CC1101_1", 1: "CC1101_2", 2: "LORA", 3: "NFC",
                4: "WIFI", 5: "BLUETOOTH", 6: "IR"}


@dataclass
class RadioSignal:
    timestamp_ms: int = 0
    module: int = 0
    frequency_mhz: float = 0.0
    rssi: int = 0
    payload: bytes = b""
    extra: str = ""

    @property
    def module_name(self) -> str:
        return MODULE_NAMES.get(self.module, f"MOD_{self.module}")

    @property
    def payload_hex(self) -> str:
        return self.payload.hex()

    def __str__(self) -> str:
        return (f"RadioSignal({self.module_name} {self.frequency_mhz:.3f}MHz "
                f"rssi={self.rssi} len={len(self.payload)} "
                f"extra={self.extra!r} data={self.payload_hex})")


# ---- minimal protobuf varint / field reader ------------------------------
def _read_varint(buf: bytes, pos: int) -> tuple[int, int]:
    result = 0
    shift = 0
    while True:
        b = buf[pos]
        pos += 1
        result |= (b & 0x7F) << shift
        if not (b & 0x80):
            break
        shift += 7
    return result, pos


def _as_int32(v: int) -> int:
    v &= 0xFFFFFFFF
    return v - 0x100000000 if v >= 0x80000000 else v


def _zigzag_decode(v: int) -> int:
    """SharkOS encodes the rssi field with zigzag (sint) despite the .proto
    declaring int32 — see hardware-utils.ino encode_radio_signal_pb()."""
    return (v >> 1) ^ -(v & 1)


def decode_radio_signal(buf: bytes) -> RadioSignal:
    """Decode a RadioSignal protobuf body (no 0xAA55 frame header)."""
    rs = RadioSignal()
    pos = 0
    n = len(buf)
    while pos < n:
        tag, pos = _read_varint(buf, pos)
        field_no = tag >> 3
        wire = tag & 0x07
        if wire == 0:  # varint
            val, pos = _read_varint(buf, pos)
            if field_no == 1:
                rs.timestamp_ms = val
            elif field_no == 2:
                rs.module = val
            elif field_no == 4:
                rs.rssi = _zigzag_decode(val)
        elif wire == 5:  # fixed32
            (fval,) = struct.unpack_from("<f", buf, pos)
            pos += 4
            if field_no == 3:
                rs.frequency_mhz = fval
        elif wire == 1:  # fixed64
            pos += 8
        elif wire == 2:  # length-delimited
            ln, pos = _read_varint(buf, pos)
            chunk = buf[pos:pos + ln]
            pos += ln
            if field_no == 5:
                rs.payload = bytes(chunk)
            elif field_no == 6:
                rs.extra = chunk.decode("utf-8", errors="replace")
        else:
            raise ValueError(f"unsupported wire type {wire} at pos {pos}")
    return rs


class FrameReassembler:
    """Feed arbitrary byte chunks; yields complete RadioSignal messages.

    Tolerates BLE notifications that split or merge frames. Non-frame bytes
    (JSON text) are surfaced via `pop_text()`.
    """

    def __init__(self) -> None:
        self._buf = bytearray()
        self._text = bytearray()

    def feed(self, data: bytes) -> list[RadioSignal]:
        self._buf.extend(data)
        out: list[RadioSignal] = []
        while True:
            idx = self._buf.find(FRAME_MAGIC)
            if idx < 0:
                # no frame marker: everything so far is probably text
                if self._buf:
                    self._text.extend(self._buf)
                    self._buf.clear()
                break
            if idx > 0:
                # bytes before the marker are text
                self._text.extend(self._buf[:idx])
                del self._buf[:idx]
            if len(self._buf) < 4:
                break  # need header
            length = self._buf[2] | (self._buf[3] << 8)
            if len(self._buf) < 4 + length:
                break  # wait for full body
            body = bytes(self._buf[4:4 + length])
            del self._buf[:4 + length]
            try:
                out.append(decode_radio_signal(body))
            except Exception:
                pass
        return out

    def pop_text(self) -> str:
        t = self._text.decode("utf-8", errors="replace")
        self._text.clear()
        return t


def decode_proto_line(line: str) -> Optional[RadioSignal]:
    """Decode a serial 'PROTO:<base64>' line into a RadioSignal."""
    line = line.strip()
    if not line.startswith("PROTO:"):
        return None
    framed = base64.b64decode(line[len("PROTO:"):])
    if len(framed) < 4 or framed[0:2] != FRAME_MAGIC:
        return None
    length = framed[2] | (framed[3] << 8)
    return decode_radio_signal(framed[4:4 + length])


# ---- self-test ------------------------------------------------------------
if __name__ == "__main__":
    # Build a synthetic RadioSignal frame and round-trip it.
    def _w_tag(f, w):
        return bytes([(f << 3) | w])

    def _w_varint(v):
        out = bytearray()
        while True:
            b = v & 0x7F
            v >>= 7
            out.append(b | (0x80 if v else 0))
            if not v:
                break
        return bytes(out)

    body = bytearray()
    body += _w_tag(1, 0) + _w_varint(123456)          # timestamp
    body += _w_tag(2, 0) + _w_varint(0)               # module CC1101_1
    body += _w_tag(3, 5) + struct.pack("<f", 345.0)   # freq
    _zz = ((-92) << 1) ^ ((-92) >> 63)  # zigzag, matching firmware encoder
    body += _w_tag(4, 0) + _w_varint(_zz & 0xFFFFFFFFFFFFFFFF)   # rssi (zigzag)
    body += _w_tag(5, 2) + _w_varint(4) + bytes([0xDE, 0xAD, 0xBE, 0xEF])
    body += _w_tag(6, 2) + _w_varint(10) + b"scan_range"
    framed = FRAME_MAGIC + struct.pack("<H", len(body)) + bytes(body)

    r = FrameReassembler()
    sigs = r.feed(b"some json text" + framed)
    assert len(sigs) == 1, sigs
    s = sigs[0]
    assert s.module_name == "CC1101_1"
    assert abs(s.frequency_mhz - 345.0) < 0.01
    assert s.rssi == -92, s.rssi
    assert s.payload_hex == "deadbeef"
    assert s.extra == "scan_range"
    assert "some json text" in r.pop_text()
    print("shark_proto self-test OK:", s)
