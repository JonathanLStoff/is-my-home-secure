---
created: 2026-11-29
updated: 2026-11-29
type: epic
status: in-progress
priority: normal
---

# VISTA-20P & ADT Panel ECP Bridge on ESP32-C6

## Description

Epic covering ESP32-C6 firmware, Wi-Fi AP/mDNS, Web UI, ECP communication, power cycling, MQTT event streaming, and Home Assistant custom component.

## Comments

### 2026-11-29T19:04:33Z · @agent

Session summary: Developed firmware core, added config backup plan, created main sketch placeholder, listed next steps. Updated adt_esp.md and source files. Ready for next agent to continue implementation and testing.

### 2026-11-29T19:06:55Z · @agent

Session handoff — implementation and documentation work is in progress across the child tickets. adt_esp.md was expanded and update-spec-doc was closed. A standalone Arduino/C++ modular firmware was added for ESP32-C6. Critical requirement added: configuration must survive every restart and must support a restorable backup. ConfigStore currently uses ESP Preferences/NVS for Wi-Fi, API password, hardware pins, reboot parameters, LED settings, keypad address, and MQTT fields. That persistence is not yet sufficient: add a serialized config-backup format, HTTP download/upload/restore endpoints, a browser Backup/Restore section, and serial backup/export/import/restore commands. Before handing off again, compile, run host-side protocol tests where possible, flash to the connected ESP32-C6, test NVS reload after reboot, and verify downloaded/restored config values.
