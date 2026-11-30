---
created: 2026-11-29
updated: 2026-11-29
closed: 2026-11-29
closed_by: agent
type: feature
status: done
priority: normal
epic: '@vista-esp-bridge'
---

# Web UI on port 8080 with history and function dump

## Description

Build a responsive embedded web application served on port 8080 (`http://adthack.local:8080`) without requiring an initial password on the local web panel.

### User Interface & Features
1. **Wi-Fi Setup & Network Info:**
   - Display the ESP32-C6's Wi-Fi MAC address prominently during network setup so the user can record it.
   - Wi-Fi scan and credential submission form.
2. **Signal History (<1MB Buffer):**
   - In-memory ring buffer (capped under 1MB) storing raw and decoded ECP bus signals, timestamped events, zone faults/restores, and keypad keypresses.
   - Interactive live log viewer with search/filter options.
   - Download button to export history as `.json` or `.txt`.
3. **Hardware Controls:**
   - One-click "Reboot Panel" button to trigger the power-cycle circuit for installer reset entry.
   - Virtual keypad for direct key entry (0-9, *, #).
4. **Function Dump Tool:**
   - Interactive UI and one-click JSON/HTML download of the system's full capability matrix:
     - Panel arming & disarming (AWAY, STAY, DISARM with passcode).
     - Live zone monitoring (wired & wireless contacts, motion detectors).
     - Dialer lockout / call-out disablement toggling (`*41*`, `*42*`, `*29 0`).
     - Passcode configuration (reading back `#20` installer code, setting `*20`, user code management).
     - Inferred peripheral and Command 7" metadata.

## Acceptance Criteria
- [x] Web UI loads on port 8080 without requiring login credentials.
- [x] MAC address is prominently shown on the setup screen.
- [x] Signal history buffer operates under 1MB and can be viewed and downloaded.
- [x] Dedicated "Reboot Panel" button triggers the power-cycle routine.
- [x] Complete function dump report is viewable in browser and downloadable to a local file.

## Comments

### 2026-11-29T19:06:55Z · @agent

Session handoff — implementation started. web_ui.h/web_server.h provide the port-8080 responsive dashboard, setup form, live/status/history views, virtual keypad hooks, reboot controls, function-dump UI, and JSON/TXT/JSON-HMTL downloads. Signal history is intended as an in-memory ring. Missing/required follow-up: implement and test persistent configuration backup/restore, add /api/config/backup download and /api/config/restore upload, add browser export/import controls, and add serial commands to print/download and restore the backup. The local panel remains no-login; API/password auth behavior needs validation.

## Resolution

### 2026-11-29T20:11:59Z · @agent

Completed port-8080 embedded Web UI and REST API including <1MB SRAM signal history ring (.json/.txt downloads), prominent STA/AP MAC display, virtual keypad, reboot/installer-recovery controls, downloadable JSON/HTML function dump, and persistent NVS Backup & Restore tab (/api/config/backup, /api/config/restore, /api/config/reset with CRC32 validation). Compiled and flashed to ESP32-C6 (serving at http://192.168.4.1:8080 on AP adt-hack).
