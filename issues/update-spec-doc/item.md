---
status: done
type: task
priority: high
created: 2026-11-29
updated: 2026-11-29
epic: '@vista-esp-bridge'
closed: 2026-11-29
---

# Update adt_esp.md specification

## Description

Revise `adt_esp.md` to serve as the definitive specification for the project, incorporating all architectural decisions and design agreements:

- **Target System & Topology:** Clarify interfacing to the Honeywell VISTA-20P brain board (`SAVS20P5`, rev `WA3000-9.12`) over its 4-wire 12V ECP bus (terminals 4, 5, 6, 7), noting relationship to ADT Command 7" panel (power source and wired-zone translation).
- **Firmware Stack:** Document shift from static ESPHome to standalone firmware (Rust if viable, otherwise modern C++ / ESP-IDF) to support dynamic web UI, AP provisioning, ring buffer history, and custom API endpoints.
- **RGB Status LED:** WS2812 RGB on GPIO 8:
  - Flashing blue: No ECP signal detected / idle searching.
  - Solid 50% brightness green: Valid ECP frames received and synced.
  - Flashing red: Bus error, framing error, or transmission collision.
- **Networking & Discovery:** Default fallback AP `adt-hack` (unsecured), station credentials stored in NVS, DHCP hostname `adthack` (for router visibility alongside MAC address), mDNS `adthack.local:8080`, and port 80 redirecting to 8080.
- **Web Interface (:8080):** Display device MAC address prominently during Wi-Fi setup; rolling <1MB signal history buffer; reboot panel button; no password on local web panel for now; full capability controls.
- **Function Dump:** Viewable and downloadable JSON/HTML capability report including zone open/close telemetry, arm/disarm execution, dialer lockout/callout toggle (*41*/*42*/*29), passcode management (*20 installer code readback/update and user code ops), and Command 7" metadata inferences.
- **Dual-Path Integration:** MQTT for real-time event streaming and state telemetry; custom Home Assistant component (`vista_ecp_bridge`) connecting via IP + password for manual status polling and reliable bidirectional command execution.

## Acceptance Criteria
- [x] `adt_esp.md` updated with all specified architectural details, pinouts, and workflows.
- [x] Document includes physical wiring diagram for ECP bus, level shifting (2N3904 + resistors), LM2596 buck converter, and panel power-cycle circuit.
- [x] Panel programming recovery steps (`*`+`#` power-on window, `#20`, `*20`, `*41*`/`*42*`) fully documented.

## Resolution

### 2026-11-29T18:51:02Z · @issuectl

Updated adt_esp.md with full standalone ESP32-C6 architecture, wiring + power-cycle schematic, WS2812 LED spec, networking, function dump, installer recovery, and dual MQTT/HA integration.
