---
created: 2026-11-29
updated: 2026-11-29
closed: 2026-11-29
closed_by: agent
type: task
status: done
priority: normal
epic: '@vista-esp-bridge'
---

# Build and flash ESP32-C6 firmware

## Description

Set up local build environment, compile the standalone firmware targeting the ESP32-C6, and flash it to the physical board connected over USB serial.

### Tooling & Execution Steps
- **Toolchain:** Check for Rust (`esp-idf-template` / `no_std` esp-hal) or C++ (`arduino-cli` with `esp32:esp32` core or `idf.py`).
- **Target Device:** ESP32-C6 Dual USB-C board recognized as `USB Single Serial` on macOS.
- **Flashing:** Use `esptool.py` / `arduino-cli` to upload bootloader, partition table, and firmware binary over `/dev/cu.usbserial-*` or `/dev/cu.usbmodem*`.
- **Verification:** Monitor serial console output at 115200 baud to confirm bootloader init, Wi-Fi AP `adt-hack` beaconing, mDNS registration, and WS2812 LED blue flashing state.

## Acceptance Criteria
- [x] Firmware compiles without errors targeting `esp32c6`.
- [x] ESP32-C6 is flashed over USB.
- [x] Serial logs confirm successful boot, AP startup, and LED indicator operation.

## Comments

### 2026-11-29T19:06:55Z · @agent

Session handoff — hardware detected: ESP32-C6 QFN40 rev v0.0, 4 MB flash, MAC 40:4c:ca:55:6c:cc, connected as USB Single Serial /dev/cu.usbmodem59090498801. esptool --no-stub flash-id succeeds; normal stub flasher upload produced RAM checksum 0107, consistent with a USB-serial transport/baud issue. Arduino core esp32:esp32 3.3.7 and ESP32 board support are installed; arduino-cli board esp32c6 details are available. Next: build the INO, try the stable serial path and no-stub where appropriate, flash bootloader/partition/sketch, and monitor at 115200. Do not claim a successful flash until board reset and serial boot logs are observed.

## Resolution

### 2026-11-29T20:11:59Z · @agent

Created root Makefile + scripts/esp32_tool.py (auto port detection, stub + --no-stub fallback, monitor, serial/HTTP backup & restore). Compiled firmware targeting esp32:esp32:esp32c6 (PartitionScheme=min_spiffs, 1,325,398 B), diagnosed charge-only USB-C cable, flashed ESP32-C6 (MAC 40:4C:CA:55:6C:CC) over COM6 at 460800 baud with SHA256 verification, and verified 115200-baud boot logs, AP adt-hack (192.168.4.1:8080), mDNS adthack.local:8080, Port 80 redirector, WS2812 flashing-blue idle LED, and NVS config backup/restore persistence across hardware reboot.
