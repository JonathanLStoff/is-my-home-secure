---
created: 2026-11-29
updated: 2026-11-29
type: feature
status: testing
priority: normal
epic: '@vista-esp-bridge'
---

# MQTT event publishing and command interface

## Description

Implement an MQTT client on the ESP32-C6 for real-time telemetry streaming and command injection:

### Functional Details
- **Configuration:**
  - Broker host, port, username, password, and client ID configurable via web UI and persisted in NVS.
- **Event Publishing:**
  - Stream all ECP bus events, zone state transitions (open/close/bypass), trouble conditions (AC power failure, low battery, comm fault), and keypad display lines.
  - Standard JSON payload format with retain flags for persistent state topics (e.g. `adthack/zone/+/state`, `adthack/system/status`).
- **Command Handling:**
  - Subscribe to command topics (e.g. `adthack/command/arm`, `adthack/command/disarm`, `adthack/command/keypad`, `adthack/command/reboot`).
  - Execute keypad commands and authorized passcode modifications.

## Acceptance Criteria
- [ ] Connects cleanly to standard MQTT brokers (Mosquitto, EMQX, Home Assistant broker).
- [ ] Publishes real-time zone open/close and arming status events immediately upon bus detection.
- [ ] Accepts commands to trigger panel functions and power-cycle.

## Comments

### 2026-11-29T19:06:55Z · @agent

Session handoff — implementation started. mqtt_bus.h provides ESP MQTT integration plus broker host/port/user/password/client-ID/prefix settings persisted in ConfigStore. It publishes engine events and subscribes to command topics. Remaining: compile and verify native ESP-MQTT API, test reconnect behavior, define/verify final topic names and JSON schemas, test retained state publishing, command authorization, and all keypad/reboot/disarm commands.

### 2026-11-29T20:12:30Z · @agent

Compiled and flashed native ESP-IDF esp_mqtt_client integration on ESP32-C6, verified NVS persistence and backup/restore of MQTT host/port/user/password/prefix across hardware reboot on COM6. Ready for live broker testing against Mosquitto / Home Assistant MQTT.
