#!/usr/bin/env python3
"""ESP32-C6 port discovery, flashing, serial monitoring, and NVS backup/restore helper."""

from __future__ import annotations

import argparse
import glob
import json
import os
import platform
import shutil
import subprocess
import sys
import time
import urllib.request
from pathlib import Path

ESP_USB_VIDS = {0x303A, 0x1A86, 0x10C4, 0x0403}


def find_esptool() -> list[str]:
    for name in ("esptool", "esptool.py"):
        exe = shutil.which(name)
        if exe:
            return [exe]

    candidates: list[str] = []
    if platform.system() == "Windows":
        local = os.environ.get("LOCALAPPDATA", "")
        if local:
            candidates.extend(
                glob.glob(
                    os.path.join(
                        local,
                        "Arduino15",
                        "packages",
                        "esp32",
                        "tools",
                        "esptool_py",
                        "*",
                        "esptool.exe",
                    )
                )
            )
    else:
        for root in (
            os.path.expanduser("~/Library/Arduino15"),
            os.path.expanduser("~/.arduino15"),
        ):
            candidates.extend(
                glob.glob(
                    os.path.join(
                        root, "packages", "esp32", "tools", "esptool_py", "*", "esptool*"
                    )
                )
            )

    if candidates:
        candidates.sort(reverse=True)
        return [candidates[0]]

    return [sys.executable, "-m", "esptool"]


def find_boot_app0() -> Path | None:
    roots = []
    if platform.system() == "Windows":
        local = os.environ.get("LOCALAPPDATA", "")
        if local:
            roots.append(Path(local) / "Arduino15")
    roots.extend([Path.home() / "Library" / "Arduino15", Path.home() / ".arduino15"])

    for root in roots:
        matches = sorted(
            root.glob("packages/esp32/hardware/esp32/*/tools/partitions/boot_app0.bin"),
            reverse=True,
        )
        if matches:
            return matches[0]
    return None


def detect_esp32_port(explicit_port: str | None = None) -> str | None:
    if explicit_port:
        return explicit_port

    try:
        from serial.tools import list_ports

        ports = list(list_ports.comports())
        preferred: list[str] = []
        fallback: list[str] = []
        for p in ports:
            dev = p.device
            desc = (p.description or "").lower()
            hwid = (p.hwid or "").lower()
            if p.vid in ESP_USB_VIDS or any(
                k in desc or k in hwid
                for k in ("esp32", "usb jtag", "usb single serial", "ch34", "cp210", "usbmodem", "usbserial")
            ):
                preferred.append(dev)
            elif dev.upper() != "COM1" and not dev.startswith("/dev/ttyS"):
                if "bluetooth" not in desc:
                    fallback.append(dev)
        if preferred:
            return preferred[0]
        if fallback:
            return fallback[0]
    except Exception:
        pass

    # Fallback via arduino-cli board list --format json
    acli = shutil.which("arduino-cli")
    if acli:
        try:
            proc = subprocess.run(
                [acli, "board", "list", "--format", "json"],
                capture_output=True,
                text=True,
                timeout=8,
                check=False,
            )
            data = json.loads(proc.stdout or "{}")
            ports_list = data.get("detected_ports", data if isinstance(data, list) else [])
            for entry in ports_list:
                port_obj = entry.get("port", {})
                addr = port_obj.get("address", "")
                label = (port_obj.get("protocol_label") or "").lower()
                props = port_obj.get("properties") or {}
                vid_hex = str(props.get("vid", "")).lower().replace("0x", "")
                if vid_hex in {"303a", "1a86", "10c4", "0403"}:
                    return addr
                if addr and addr.upper() != "COM1" and "serial" in label and "bluetooth" not in addr.lower():
                    return addr
        except Exception:
            pass

    return None


def build_write_flash_args(build_dir: Path, sketch_name: str) -> list[str]:
    # Prefer split partition images over merged.bin so 0x9000 NVS config survives firmware updates!
    bootloader = build_dir / f"{sketch_name}.ino.bootloader.bin"
    partitions = build_dir / f"{sketch_name}.ino.partitions.bin"
    app = build_dir / f"{sketch_name}.ino.bin"
    if bootloader.exists() and partitions.exists() and app.exists():
        args = [
            "0x0",
            str(bootloader),
            "0x8000",
            str(partitions),
        ]
        boot_app0 = find_boot_app0()
        if boot_app0 and boot_app0.exists():
            args.extend(["0xe000", str(boot_app0)])
        args.extend(["0x10000", str(app)])
        return args

    merged = build_dir / f"{sketch_name}.ino.merged.bin"
    if merged.exists():
        return ["0x0", str(merged)]

    raise FileNotFoundError(
        f"Compiled firmware binaries not found in {build_dir}. Run 'make build' first."
    )

def cmd_port(args: argparse.Namespace) -> int:
    port = detect_esp32_port(args.port)
    if not port:
        print(
            "ERROR: No ESP32 USB serial port detected (only motherboard COM1 or none present).\n"
            "Check that:\n"
            "  1. A data-capable USB-C cable (not charge-only) connects the ESP32-C6 to this machine.\n"
            "  2. Try the 'USB' (native USB-C JTAG/CDC) or 'UART/COM' USB-C port on the Dual USB-C board.\n"
            "  3. Or pass PORT=COMx explicitly (e.g., 'make flash PORT=COM4').",
            file=sys.stderr,
        )
        return 2
    print(port)
    return 0


def run_esptool_flash(
    esptool_cmd: list[str],
    port: str,
    baud: int,
    no_stub: bool,
    flash_args: list[str],
) -> subprocess.CompletedProcess[str]:
    cmd = list(esptool_cmd)
    cmd.extend(["--chip", "esp32c6", "--port", port, "--baud", str(baud)])
    if no_stub:
        cmd.append("--no-stub")
    cmd.extend(
        [
            "--before",
            "default-reset",
            "--after",
            "hard-reset",
            "write-flash",
            "-z",
            "--flash-mode",
            "dio",
            "--flash-freq",
            "80m",
            "--flash-size",
            "4MB",
            *flash_args,
        ]
    )
    print(f"[FLASH] Running: {' '.join(cmd)}", flush=True)
    return subprocess.run(cmd, text=True)


def _open_serial_no_reset(port: str, baud: int, timeout: float):
    import serial

    ser = serial.Serial()
    ser.port = port
    ser.baudrate = baud
    ser.timeout = timeout
    ser.dtr = False
    ser.rts = False
    ser.open()
    return ser


def verify_serial_boot(port: str, baud: int = 115200, timeout_s: float = 10.0) -> bool:
    try:
        import serial  # noqa: F401
    except ImportError:
        print("[VERIFY] pyserial not installed; skipping post-flash boot capture.")
        return False

    print(f"[VERIFY] Monitoring {port} @ {baud} baud for up to {timeout_s:.0f}s...", flush=True)
    deadline = time.monotonic() + timeout_s
    seen_ready = False
    try:
        with _open_serial_no_reset(port, baud, 0.25) as ser:
            ser.write(b"\nSTATUS\n")
            next_probe = time.monotonic() + 2.0
            while time.monotonic() < deadline:
                raw = ser.readline()
                if raw:
                    line = raw.decode("utf-8", errors="replace").rstrip()
                    if line:
                        print(f"  {line}", flush=True)
                    if any(
                        marker in line
                        for marker in ("[BOOT] Ready!", "VISTA-20P & ADT Panel ECP Bridge", '"config_crc32"', "[STATUS]")
                    ):
                        seen_ready = True
                        break
                elif time.monotonic() >= next_probe:
                    ser.write(b"\nSTATUS\n")
                    next_probe = time.monotonic() + 2.0
    except Exception as exc:
        print(f"[VERIFY] Serial open notice: {exc}", file=sys.stderr)
        return False

    return seen_ready


def cmd_flash(args: argparse.Namespace) -> int:
    port = detect_esp32_port(args.port)
    if not port:
        return cmd_port(args)

    build_dir = Path(args.build_dir)
    flash_args = build_write_flash_args(build_dir, args.sketch)
    esptool_cmd = find_esptool()

    if args.no_stub:
        res = run_esptool_flash(esptool_cmd, port, args.baud, True, flash_args)
    else:
        res = run_esptool_flash(esptool_cmd, port, args.baud, False, flash_args)
        if res.returncode != 0:
            fallback_baud = min(args.baud, 115200)
            print(
                f"\n[FLASH] Stub upload exited with {res.returncode}; retrying with "
                f"--no-stub @ {fallback_baud} baud (avoids CH343/USB-CDC stub RAM checksum 0107)...",
                flush=True,
            )
            time.sleep(1.0)
            res = run_esptool_flash(esptool_cmd, port, fallback_baud, True, flash_args)

    if res.returncode != 0:
        return res.returncode

    if not args.skip_verify:
        time.sleep(1.2)
        ok = verify_serial_boot(port, 115200, timeout_s=10.0)
        if ok:
            print("[FLASH] Verified ESP32-C6 boot & serial telemetry!", flush=True)
        else:
            print(
                "[FLASH] Flash succeeded, but boot banner was not observed on this port "
                "(check other USB-C port or run 'make monitor').",
                flush=True,
            )
    return 0


def cmd_monitor(args: argparse.Namespace) -> int:
    port = detect_esp32_port(args.port)
    if not port:
        return cmd_port(args)

    try:
        import serial
    except ImportError:
        acli = shutil.which("arduino-cli")
        if acli:
            return subprocess.call(
                [acli, "monitor", "-p", port, "-c", f"baudrate={args.baud}"]
            )
        print("ERROR: pyserial or arduino-cli required for monitor", file=sys.stderr)
        return 1

    print(f"[MONITOR] Connected to {port} @ {args.baud} baud (Ctrl+C to exit)...", flush=True)
    with _open_serial_no_reset(port, args.baud, 0.2) as ser:
        ser.write(b"\nSTATUS\n")
        try:
            while True:
                raw = ser.readline()
                if raw:
                    print(raw.decode("utf-8", errors="replace"), end="", flush=True)
        except KeyboardInterrupt:
            print("\n[MONITOR] Closed.")
    return 0


def cmd_backup(args: argparse.Namespace) -> int:
    out_path = Path(args.file)
    out_path.parent.mkdir(parents=True, exist_ok=True)

    if args.host:
        url = f"http://{args.host}:{args.http_port}/api/config/backup?auth=1"
        req = urllib.request.Request(url, headers={"X-API-Password": args.api_password})
        with urllib.request.urlopen(req, timeout=10) as resp:
            payload = resp.read().decode("utf-8")
        json.loads(payload)
        out_path.write_text(payload, encoding="utf-8")
        print(f"[BACKUP] Saved HTTP config backup to {out_path}")
        return 0

    port = detect_esp32_port(args.port)
    if not port:
        return cmd_port(args)

    import serial

    with _open_serial_no_reset(port, 115200, 0.5) as ser:
        ser.reset_input_buffer()
        ser.write(b"\nBACKUP\n")
        in_block = False
        lines: list[str] = []
        deadline = time.monotonic() + 6.0
        while time.monotonic() < deadline:
            line = ser.readline().decode("utf-8", errors="replace").strip()
            if line == "BEGIN_VISTA_CONFIG_BACKUP":
                in_block = True
                lines.clear()
            elif line == "END_VISTA_CONFIG_BACKUP" and in_block:
                payload = json.dumps(json.loads("\n".join(lines)), indent=2)
                out_path.write_text(payload + "\n", encoding="utf-8")
                print(f"[BACKUP] Saved serial config backup from {port} to {out_path}")
                return 0
            elif in_block:
                lines.append(line)

    print("ERROR: Timed out waiting for BEGIN_VISTA_CONFIG_BACKUP on serial", file=sys.stderr)
    return 1


def cmd_restore(args: argparse.Namespace) -> int:
    in_path = Path(args.file)
    if not in_path.exists():
        print(f"ERROR: Backup file not found: {in_path}", file=sys.stderr)
        return 1
    compact = json.dumps(json.loads(in_path.read_text(encoding="utf-8")), separators=(",", ":"))

    if args.host:
        url = f"http://{args.host}:{args.http_port}/api/config/restore?auth=1"
        req = urllib.request.Request(
            url,
            data=compact.encode("utf-8"),
            method="POST",
            headers={
                "Content-Type": "application/json",
                "X-API-Password": args.api_password,
            },
        )
        with urllib.request.urlopen(req, timeout=10) as resp:
            body = resp.read().decode("utf-8")
        print(f"[RESTORE] HTTP response: {body}")
        return 0

    port = detect_esp32_port(args.port)
    if not port:
        return cmd_port(args)

    import serial

    with _open_serial_no_reset(port, 115200, 0.5) as ser:
        ser.reset_input_buffer()
        ser.write(f"\nRESTORE {compact}\n".encode("utf-8"))
        deadline = time.monotonic() + 6.0
        while time.monotonic() < deadline:
            line = ser.readline().decode("utf-8", errors="replace").strip()
            if '"action":"config_restore"' in line:
                print(f"[RESTORE] {line}")
                parsed = json.loads(line)
                return 0 if parsed.get("ok") else 1

    print("ERROR: Timed out waiting for restore confirmation on serial", file=sys.stderr)
    return 1


def main() -> int:
    parser = argparse.ArgumentParser(description="ESP32-C6 VISTA ECP Bridge Tool")
    sub = parser.add_subparsers(dest="cmd", required=True)

    p_port = sub.add_parser("port", help="Print auto-detected ESP32 serial port")
    p_port.add_argument("--port", default=None)
    p_port.set_defaults(func=cmd_port)

    p_flash = sub.add_parser("flash", help="Flash compiled ESP32-C6 firmware")
    p_flash.add_argument("--port", default=None)
    p_flash.add_argument("--baud", type=int, default=460800)
    p_flash.add_argument("--no-stub", action="store_true")
    p_flash.add_argument("--skip-verify", action="store_true")
    p_flash.add_argument("--build-dir", default="build/esp32c6")
    p_flash.add_argument("--sketch", default="vista_ecp_bridge")
    p_flash.set_defaults(func=cmd_flash)

    p_mon = sub.add_parser("monitor", help="Open 115200-baud serial monitor")
    p_mon.add_argument("--port", default=None)
    p_mon.add_argument("--baud", type=int, default=115200)
    p_mon.set_defaults(func=cmd_monitor)

    p_bak = sub.add_parser("backup", help="Export persistent NVS config backup")
    p_bak.add_argument("--port", default=None)
    p_bak.add_argument("--host", default=None)
    p_bak.add_argument("--http-port", type=int, default=8080)
    p_bak.add_argument("--api-password", default="adthack")
    p_bak.add_argument("--file", default="backup/adthack-config-backup.json")
    p_bak.set_defaults(func=cmd_backup)

    p_res = sub.add_parser("restore", help="Restore NVS config backup from JSON file")
    p_res.add_argument("--port", default=None)
    p_res.add_argument("--host", default=None)
    p_res.add_argument("--http-port", type=int, default=8080)
    p_res.add_argument("--api-password", default="adthack")
    p_res.add_argument("--file", default="backup/adthack-config-backup.json")
    p_res.set_defaults(func=cmd_restore)

    args = parser.parse_args()
    return args.func(args)


if __name__ == "__main__":
    raise SystemExit(main())
