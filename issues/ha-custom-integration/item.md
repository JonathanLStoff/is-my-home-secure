---
status: open
type: feature
priority: normal
created: 2026-11-29
updated: 2026-11-29
epic: '@vista-esp-bridge'
---

# Home Assistant custom integration (IP & password)

## Description

Develop a standalone Home Assistant custom integration (`custom_components/vista_ecp_bridge`) tailored to the ESP32-C6 bridge.

### Functional Details
- **Configuration Flow (`config_flow.py`):**
  - Prompt user for ESP32 IP address (or auto-discover via mDNS/Zeroconf `_adthack._tcp.local`) and API password.
  - Test connection against `http://<ip>:8080/api/status` before completing setup.
- **Entity Model:**
  - `alarm_control_panel`: Reflects state (armed_away, armed_home, disarmed, triggered) and handles arm/disarm actions.
  - `binary_sensor`: Real-time state of each detected physical/wireless zone (doors, windows, motion).
  - `sensor`: System trouble status (AC power, battery, chime mode).
  - `button`: Dedicated buttons for "Reboot Panel" and "Dump Functions".
- **Reliability & Polling:**
  - Uses direct HTTP / WebSocket connection to avoid dependency on an external MQTT broker.
  - Provides active status polling backup in case of missed push messages.

## Acceptance Criteria
- [ ] Installable in Home Assistant under `custom_components/vista_ecp_bridge`.
- [ ] Config flow successfully adds the integration using ESP IP + password.
- [ ] Generates alarm control panel and binary sensors for all active zones.
- [ ] Arm/disarm and reboot panel buttons execute reliably from the HA dashboard.

## Comments

### 2026-11-29T19:06:55Z · @agent

Session handoff — no implementation files were created yet. Firmware REST endpoints now exist for status, command, reboot, history, function dump, Wi-Fi, and configuration. Custom integration work should use IP or mDNS discovery plus X-API-Password, create alarm/binary-sensor/sensor/button entities, and preserve direct-HTTP polling fallback. Remaining: create custom_components/vista_ecp_bridge, implement config_flow and coordinator, test setup and arm/disarm/reboot actions, and align entity payloads with the actual /api/status JSON.
