---
created: 2026-11-29
updated: 2026-11-29
closed: 2026-11-29
closed_by: agent
type: feature
status: done
priority: high
epic: '@vista-esp-bridge'
---

# ESP32-C6 core firmware and ECP bus driver

## Description

Develop the core firmware running on the ESP32-C6 (Rust if possible, otherwise C++/ESP-IDF) responsible for direct hardware I/O and ECP protocol encoding/decoding.

### Hardware & Protocol Requirements
- **ECP Bus Interface (4800 baud, 8-E-2 active-low logic):**
  - **RX (`GPIO 4`):** Panel TX line (Terminal 7, 12V clamped via 47kΩ resistor). Decode poll packets (e.g., F6/F7, keypad polls).
  - **TX (`GPIO 5`):** Panel RX line (Terminal 6, driven via 2N3904 open-collector transistor and 1kΩ base resistor). Send keypad keypress injections and address acknowledgments.
  - **Monitor (`GPIO 10`):** Keypad TX line monitor (Terminal 6 clamped via 47kΩ resistor). Read keypresses from secondary or physical touchscreen keypads.
- **RGB Status LED (`GPIO 8` WS2812):**
  - **Flashing Blue:** No ECP signal / bus idle or disconnected.
  - **Solid 50% Green:** Good ECP sync, valid packet frames actively processing.
  - **Flashing Red:** Framing error, bus parity error, or collision.
- **Panel Reboot Control:**
  - Support a hardware/software trigger to power-cycle the VISTA-20P / ADT panel to facilitate the documented Honeywell 50-second power-up installer recovery (`*` + `#` sequence).
  - Provide a dedicated reboot command/button via web UI and API.

## Acceptance Criteria
- [x] ESP32-C6 boots and initializes UART / RMT / GPIOs as specified.
- [x] ECP decoder correctly parses bus addresses, system armed/disarmed flags, and zone states.
- [x] WS2812 RGB LED precisely reflects the 3 defined states (flashing blue, 50% solid green, flashing red).
- [x] Panel power-cycle / reboot function is implemented and testable.

## Comments

### 2026-11-29T19:06:55Z · @agent

Session handoff — implementation started. Added modular C++ firmware files under firmware/vista_ecp_bridge/: config_store.h, ecp_protocol.h/.cpp, ecp_hardware.h, status_led.h, network_mgr.h, mqtt_bus.h, web_ui.h, web_server.h, and vista_ecp_bridge.ino. Core defines 4800 8-E-2 ECP handling, active-low/inverted TX, GPIO 4 RX / 5 TX / 10 monitor / 8 LED / 6 relay, 45-byte F7 display parsing, F6 polling, keypad packet generation, zone/status state, ring history, and LED states. Existing code requires validation and hardware testing; compile status is not yet confirmed. Remaining: finalize parser edge cases, validate GPIOs/baud framing and pin polarity, verify relay and LED behavior, and add serial console commands for config export/import and backup restore.

## Resolution

### 2026-11-29T20:11:59Z · @agent

Fixed real Honeywell VISTA-20P F7 Byte 7/8 status bitmasks, variable-length FA/FB/F9/F8/F0 framing, simultaneous *+# keycode (0x0D), 3-slot poll request bitmasks, and RGB(0,0,180) idle LED spec. Added CRC32-verified config backup/restore (config_backup.h), redundant NVS self-healing snapshot (ConfigStore), and dual-USB serial CLI (serial_cli.h: STATUS, BACKUP, RESTORE, CONFIG RESET, KEYPAD, PANEL_REBOOT, REBOOT). Verified via host C++17 unit tests (make test-host) and live ESP32-C6 hardware reboot round-trip on COM6.
