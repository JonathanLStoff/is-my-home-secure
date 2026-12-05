# Project Specification: ESP32-C6 VISTA-20P & ADT Panel ECP Bus Bridge

> **Quick Bench Reference:** See **[`wiring.md`](./wiring.md)** (and [`wiring.svg`](./wiring.svg)) for the GitHub-rendered wire-by-wire flowchart, `2N3904` pinout, and interactive checklist (also served live on the ESP32-C6 at `http://adthack.local:8080/wiring`).

## 1. System Overview & Topology

This project implements a standalone **ESP32-C6** hardware bridge and local security controller interfacing directly with a **Honeywell / Ademco VISTA-20P** brain board (`SAVS20P5`, PCB `D45203131`, firmware revision `WA3000-9.12`) over its 4-wire 12V **ECP (Enhanced Console Protocol)** keypad bus.

### Target Hardware Relationship (VISTA-20P + ADT Command 7")
* **VISTA-20P Brain Board (`SAVS20P5` / `WA3000-9.12`):** Serves as the primary wired security controller, 12V DC auxiliary power supply (`12.0V–13.8V` float-charged), wired zone termination panel, and 4-wire ECP communication bus host (Terminals `4`, `5`, `6`, `7`).
* **ADT Command 7" Panel & Takeover Peripherals:** In upgraded ADT installations, the VISTA-20P enclosure provides auxiliary DC power and hosts wired contact loops (or a wired-to-wireless takeover translator / legacy AUI touchscreen & `YTA00B-1.6` CellGuard communicator) feeding the ADT Command 7" ecosystem. Interfacing directly on the VISTA-20P ECP bus provides deterministic, cloud-free visibility into wired/expander zones, keypad bus traffic, installer configuration fields, and power state while coexisting cleanly with attached keypads and translators.

```
┌────────────────────────────────────────────────────────────────────────────┐
│                   Honeywell VISTA-20P (SAVS20P5 / WA3000-9.12)             │
│  [Term 1/2: 16.5VAC]  [Batt 12V]  [Term 4: AUX-] [Term 5: AUX+] [T6: GRN] [T7: YEL]
└──────────┬────────────────┬──────────────┬──────────────┬───────────┬─────────┬────┘
           │ (NC Relay)     │              │              │           │         │
           ▼                │              ▼              ▼           │         │
   ┌───────────────┐        │        ┌─────────────────────────┐      │         │
   │ Power-Cycle   │        │        │ LM2596 Buck (HW-411)    │      │         │
   │ Relay Module  │◄──┐    │        │ Trimmed to 5.00V DC     │      │         │
   └───────────────┘   │    │        └─────┬─────────────┬─────┘      │         │
                       │    │              │ GND         │ +5.00V     │         │
                       │    ▼              ▼             ▼            ▼         ▼
                 ┌─────┴────────────────────────────────────────────────────────────┐
                 │  GPIO 6 (Reboot)       GND           5V       GPIO 5/10   GPIO 4 │
                 │                                              (2N3904+47k) (47kΩ) │
                 │                ESP32-C6 Dual USB-C Bridge ("adthack")            │
                 │            GPIO 8: WS2812 Status LED  |  Wi-Fi 6 (2.4 GHz)       │
                 └───────────────┬───────────────────────────────┬──────────────────┘
                                 │ HTTP :8080 / :80              │ MQTT (JSON)
                    ┌────────────┴────────────┐     ┌────────────┴────────────┐
                    ▼                         ▼     ▼                         ▼
          Local Browser Web UI      Home Assistant Integration         MQTT Broker
       http://adthack.local:8080   (vista_ecp_bridge: IP + Pass)   (adthack/zone/+/state)
       - Open LAN UI (no login)    - Polling + Direct REST Cmds    - Real-Time Telemetry
       - <1MB Signal Ring Buffer   - Alarm Panel, Zones, Trouble   - Remote Command Bus
       - Function Dump & Reboot
```

---

## 2. Firmware Architecture Stack

Instead of a static ESPHome configuration, the ESP32-C6 runs **standalone C++17 / ESP-IDF v5.x firmware** (built via `arduino-cli` targeting `esp32:esp32:esp32c6` core `3.3.7`). This architecture enables:
1. **Deterministic Dual-UART ECP Driver:** Hardware `UART1` (`GPIO 4` RX, `GPIO 5` inverted TX) + `LP_UART` / `UART0-aux` or interrupt-driven bit/UART monitor (`GPIO 10`) running at `4800` baud, `8-E-2` (8 data bits, Even parity, 2 stop bits) with parity/framing error detection and bus collision monitoring.
2. **Dynamic Embedded Web Application (`:8080`) & Port `80` Redirector:** Zero-dependency single-page dashboard served directly from flash with REST endpoints, captive portal provisioning, live `<1MB` SRAM ring buffer inspection, and downloadable JSON/HTML function capability dumps.
3. **NVS Configuration Persistence:** Stores Wi-Fi station credentials, API password (for Home Assistant authentication), MQTT broker parameters, virtual keypad address (default `17`), UART polarity flags, and relay GPIO/timing settings in non-volatile flash (`Preferences` / NVS).
4. **Native MQTT & Home Assistant Dual-Path Support:** Simultaneous ESP-IDF `esp_mqtt_client` event streaming and authenticated HTTP polling/command endpoints (`/api/status`, `/api/command`, `/api/reboot`, `/api/function-dump`).

---

## 3. Hardware Pinout, Level Shifting & Power-Cycle Circuit

The VISTA-20P ECP bus operates at `12.0V–13.8V` while the ESP32-C6 is strictly `3.3V` logic.
* **Receive & Monitor (`GPIO 4`, `GPIO 10`):** Use single inline `47kΩ` current-limiting resistors, limiting ESP32-C6 ESD clamp current to $\approx 0.22\text{ mA}$ at $13.8\text{ V}$ while preserving standard non-inverted logic polarity (`+12V` idle = `HIGH`, `0V` start bit = `LOW`).
* **Transmit (`GPIO 5`):** Drives a `2N3904` NPN open-collector transistor through a `1kΩ` base resistor to pull VISTA Terminal 6 (`Green`) to `GND` without back-feeding 12V into the MCU. Because the NPN stage inverts logic, `GPIO 5` is configured with **hardware UART TX inversion** (`GPIO 5 LOW` at idle keeps the transistor OFF and the bus at `+12V`; `GPIO 5 HIGH` pulls the bus `LOW`).
* **Panel Power-Cycle Circuit (`GPIO 6`):** Drives a 3.3V-compatible transistor/optoisolated 5V SPDT relay module whose **Normally Closed (`NC`)** contact is wired in series with the panel power input (with backup battery disconnected or switched via dual-pole relay during maintenance). Triggering a reboot pulses `GPIO 6 HIGH` for `5000 ms`, opening power cleanly and restoring it so the ESP32-C6 can optionally inject the `*` + `#` (`0x0D` Keypair B) installer recovery chord within Honeywell's 50-second power-up window.

### Complete Pinout Table

| ESP32-C6 Pin | Role | Interface / Level-Shifting Circuit | Panel / Power Connection |
| :--- | :--- | :--- | :--- |
| **`5V`** | Power Input | Direct from calibrated **LM2596 `OUT+`** *(trim to **5.00V DC** before connecting ESP32!)* | **LM2596 `IN+`** $\leftarrow$ **VISTA Terminal 5** (`AUX +12V`) |
| **`GND`** | Common Ground | Shared ground across VISTA-20P, LM2596, ESP32-C6, 2N3904 Emitter, & Relay | **LM2596 `OUT-` / `IN-`** $\leftarrow$ **VISTA Terminal 4** (`AUX -`) |
| **`GPIO 4`** | **ECP RX** *(Panel Data Out)* | **1× `47kΩ` resistor** inline (`invert_rx = false`, `4800 8E2`) | **VISTA Terminal 7** (`Yellow` — Panel TX) |
| **`GPIO 5`** | **ECP TX** *(Panel Data In)* | **1× `1kΩ` resistor** $\rightarrow$ **2N3904 Base** (`invert_tx = true`)<br>• **Emitter** (Pin 1, left) $\rightarrow$ **`GND`**<br>• **Collector** (Pin 3, right) $\rightarrow$ Bus | **VISTA Terminal 6** (`Green` — Panel RX) |
| **`GPIO 10`** | **ECP Monitor** *(Keypad TX)* | **1× `47kΩ` resistor** inline (`invert_mon = false`, `4800 8E2`) | **VISTA Terminal 6** (`Green` — shares terminal with 2N3904 Collector) |
| **`GPIO 8`** | **RGB Status LED** | Onboard **WS2812** addressable RGB LED (RMT driver) | Onboard ESP32-C6 DevKit RGB LED |
| **`GPIO 6`** | **Panel Reboot** | Active-HIGH relay driver output (`5000 ms` pulse default) | Relay `IN`; Relay `COM`/`NC` inline with Panel Power |

### Wiring & Level-Shifter Schematic

```
VISTA-20P Terminal 7 (Yellow, Panel TX 12V) ──────[ 47kΩ ]──────► ESP32-C6 GPIO 4  (ECP RX)

VISTA-20P Terminal 6 (Green, Panel RX 12V)  ──┬───[ 47kΩ ]──────► ESP32-C6 GPIO 10 (ECP Monitor)
                                              │
                                              └─── Collector (Pin 3)
                                                     │
                                                   2N3904 (NPN, flat face front, legs down: 1=E, 2=B, 3=C)
                                                     ├── Base (Pin 2) ◄──[ 1kΩ ]── ESP32-C6 GPIO 5 (ECP TX, Inverted)
                                                     ▼
                                                  Emitter (Pin 1) ───────────────► Common GND

VISTA-20P Terminal 5 (AUX +12V) ──► LM2596 IN+ ──► LM2596 OUT+ (5.00V) ──────────► ESP32-C6 5V
VISTA-20P Terminal 4 (AUX GND)  ──► LM2596 IN- ──► LM2596 OUT- (GND)   ──────────► ESP32-C6 GND
```

> **Safety Calibration Step:** Always disconnect the ESP32-C6 before powering the LM2596 (`HW-411`) for the first time. Measure `OUT+` to `OUT-` with a multimeter and turn the `W103` trimpot counter-clockwise until output reads **`5.00V ± 0.05V`** before wiring to the ESP32-C6 `5V` pin.

---

## 4. WS2812 RGB Status LED Specification (`GPIO 8`)

The onboard WS2812 LED provides immediate physical diagnostics of ECP bus health:

| Bus Condition | LED Behavior | RGB / Timing | Trigger Criteria |
| :--- | :--- | :--- | :--- |
| **No Signal / Idle** | **Flashing Blue** | `RGB(0, 0, 180)` @ `1 Hz` (`500ms` on / `500ms` off) | Boot state, bus disconnected, or no valid ECP frame seen within `5000 ms`. |
| **ECP Synced (Good)** | **Solid 50% Green** | `RGB(0, 128, 0)` steady | Valid checksum-verified ECP frames (`F7`/`F6`/`F2`/`F8`–`FB`) actively received within the last `5000 ms` with no active bus error. |
| **Bus Error / Fault** | **Flashing Red** | `RGB(200, 0, 0)` @ `4 Hz` (`125ms` on / `125ms` off) | UART parity error, framing error, ECP checksum failure, or TX bus collision detected (holds error indication for `3000 ms` after fault clears). |

---

## 5. Networking, Provisioning & Service Discovery

* **Provisioning Fallback AP (`adt-hack`):**
  * On first boot (no saved SSID in NVS) or if Wi-Fi station association fails after timeout (`15s`), the ESP32-C6 starts an **open (unsecured) Wi-Fi Access Point** with SSID **`adt-hack`** (`192.168.4.1`).
  * Starts a captive DNS responder resolving wildcard queries on the AP subnet to `192.168.4.1` while periodically retrying configured STA credentials in `WIFI_AP_STA` mode if credentials exist.
* **Station Mode & Router Identification (`adthack`):**
  * Explicitly sets the interface DHCP hostname to **`adthack`** (`WiFi.setHostname("adthack")`) *prior* to `WiFi.begin(...)` so home routers display `adthack` alongside the ESP32-C6's MAC address (`40:4C:CA:55:6C:CC`) in their DHCP lease tables.
  * Persists Wi-Fi SSID and PSK in NVS (`vista_cfg` namespace) for automatic reconnection across power cycles.
* **mDNS & Port Redirection:**
  * Starts mDNS responder answering **`adthack.local`**.
  * Advertises `_http._tcp` and `_adthack._tcp` on port **`8080`** (including TXT metadata `mac`, `version`, `board=esp32c6`).
  * Runs a lightweight HTTP listener on **port `80`** issuing an immediate `HTTP 302` redirect to `http://<host>:8080/` so navigating to `http://adthack.local` or bare IP automatically opens `:8080`.

---

## 6. Web Interface (`:8080`), Ring Buffer & Function Dump

The primary web UI is served at **`http://adthack.local:8080/`** with **no login password required** on the local web dashboard.

### Core Web UI Modules
1. **Network & Identity Banner:**
   * Displays the ESP32-C6 **Wi-Fi Station MAC Address** (and SoftAP MAC), current IP, hostname (`adthack`), RSSI, and ECP sync badge prominently at the top of the page and inside the Wi-Fi setup card so the operator can record the MAC before joining a home VLAN.
   * Provides live Wi-Fi network scanning and NVS credential save/reconnect.
2. **Signal History (`<1MB` In-Memory Ring Buffer):**
   * Fixed-allocation SRAM ring buffer (`256 KB` cap, strictly `< 1 MB`, holding ~2,000 structured ECP/system records without heap fragmentation).
   * Records millisecond uptime/epoch timestamp, direction (`RX`, `TX`, `MON`, `SYS`, `ERR`), packet type (`F7`, `F6`, `F2`, `FA`, `KEY`, `FAULT`), raw hex bytes, and decoded summary (LCD lines, status flags, zone transitions, keypresses).
   * Interactive live viewer with text/type filtering, pause/auto-scroll, clear, and one-click **`.json`** and **`.txt`** file downloads (`/api/history?format=json` and `/api/history?format=txt`).
3. **Hardware Controls & Virtual Keypad:**
   * **Reboot Panel** button (`POST /api/reboot`) triggering the `GPIO 6` power-cycle relay, plus a **Reboot + `*`+`#` Installer Recovery** action that automatically transmits the `0x0D` (`*`+`#`) chord once ECP polling resumes after power-up.
   * Interactive **Virtual 6160 Keypad** (`0–9`, `*`, `#`, `*+#` chord, `Stay`, `Away`, `Disarm`, `Chime`, `Bypass`) injecting ECP keypad frames as virtual keypad address `17` (configurable `16–23`).
4. **Function Dump Tool (`/api/function-dump`):**
   * Viewable directly in the browser UI and downloadable as standalone **`.json`** (`/api/function-dump?format=json`) or self-contained **`.html`** (`/api/function-dump?format=html`).
   * Reports live state + executable routines + documented ECP command sequences across five capability domains:
     1. **Arming & Disarming:** `AWAY` (`[Code]+2`), `STAY` (`[Code]+3`), `NIGHT-STAY` (`[Code]+33`), `INSTANT` (`[Code]+7`), `MAXIMUM` (`[Code]+4`), `DISARM` (`[Code]+1`), Quick Arm (`#+2` / `#+3`).
     2. **Zone Open/Close Telemetry:** Live table of wired zones (`1–8`) and expansion/RF zones (`9–64`) with current status (`CLOSED`, `OPEN/FAULT`, `CHECK/TROUBLE`, `BYPASSED`, `ALARM`), fault counters, and last-transition timestamps.
     3. **Dialer Lockout & Call-Out Disablement:** One-click macros and instructions while in Installer Programming to clear primary/secondary central-station phone numbers (`*41*`, `*42*`), disable IP/GSM/LRR communicator (`*29 0`), and disable dynamic signaling/callout retries (`*49`, `*94*`) so offline testing never dials out or raises `FC` (`Comm Failure`) trouble.
     4. **Passcode Readback & Management:** Automated `#20` Installer Code readback parser (captures the 4 sequential two-digit display frames `00`–`09` emitted on `F7` LCD lines and reconstructs the 4-digit installer PIN), `*20 [NNNN]` installer code update, and `[Master] + 8 + [02..33] + [NNNN]` user code management.
     5. **Bus Inventory & ADT Command 7" Inferences:** Passive enumeration of active keypad/AUI addresses from `F7` address masks and `F6`/`F2` bus traffic, AC/Battery health, and inferred topology showing how the VISTA-20P board supplies auxiliary power and wired-zone loops to the ADT Command 7" takeover environment.
5. **Persistent Configuration Backup & Restore (`/api/config/backup`, `/api/config/restore`):**
   * All Wi-Fi, mDNS hostname, API password, ECP pin/polarity, relay pulse, and MQTT settings are stored in NVS (`vista_cfg`) alongside a redundant **CRC32-verified** JSON snapshot (`vista_ecp_bridge_config_v1`) for automatic self-healing across restarts.
   * **Web UI Backup & Restore Tab:** One-click `.json` download (`/api/config/backup?download=1`), live JSON preview, file/paste restore with strict CRC32 & schema verification (`POST /api/config/restore`), and factory defaults reset (`POST /api/config/reset`).
   * **Dual-USB Serial CLI (`115200` baud on both `UART0` and native `USB` ports):** Supports `STATUS`, `BACKUP` (`CONFIG EXPORT`), `RESTORE <json>` (`CONFIG IMPORT <json>`), `CONFIG RESET`, `KEYPAD <keys>`, `PANEL_REBOOT`, and `REBOOT`.

---

## 7. VISTA-20P Panel Programming & Installer Recovery Reference

If the existing ADT installer code (commonly `6321` on ADT panels or `4112` Honeywell factory default) is unknown, use the hardware power-cycle recovery sequence:

1. **Enter Installer Programming via 50-Second Power-Up Backdoor:**
   * Disconnect backup battery lead (or switch both AC and battery through the reboot relay) and click **Reboot Panel** (or **Reboot + Auto `*`+`#`** in the Web UI).
   * Within **50 seconds** of power restoration, hold **`*` and `#` simultaneously** on the keypad (or send the ECP `0x0D` chord from the Web UI).
   * Unless locked out via `*98`, the panel enters Installer Programming and displays **`20`** (`Installer Code`) on the alpha prompt.
2. **Read Back Current Installer Code (`#20`):**
   * Press **`#` `2` `0`**. The panel steps through the 4 digits one at a time as two-digit numbers (`06` $\rightarrow$ `03` $\rightarrow$ `02` $\rightarrow$ `01` = `6321`), which the bridge automatically logs and decodes in the Function Dump & Signal History.
3. **Set Known Installer Code (`*20`):**
   * Press **`*` `2` `0` `[4-digit new installer code]`** (panel beeps 3 times to confirm).
4. **Disable Central Station Dialer & Communicator Call-Out:**
   * Clear Primary Phone Number: **`*` `4` `1` `*`** (3 confirmation beeps).
   * Clear Secondary Phone Number: **`*` `4` `2` `*`** (3 confirmation beeps).
   * Disable IP / GSM / CellGuard Communicator (`LRR`): **`*` `2` `9` `0`**.
5. **Enable Virtual Keypad Address `17` on Partition 1 (`*190`):**
   * Press **`*` `1` `9` `0`** $\rightarrow$ **`1`** (Partition 1 enabled) $\rightarrow$ **`0`** (normal sound, no suppression).
   * *(Note: Address `16` is always enabled by default; `*190`–`*196` correspond to keypad addresses `17`–`23`).*
6. **Exit Installer Programming Safely (`*99`):**
   * Always exit with **`*` `9` `9`**, which allows future re-entry via `[Installer Code] + 800` **and** via the `*` + `#` power-up window. *(Never exit with `*98`, which inhibits `*` + `#` power-up entry).*
7. **Disarm & Reset Passcodes to `1234` (`reset_passcodes_1234`):**
   * Available on the Web UI (**Dashboard** & **Function Dump** tabs) and via `POST /api/command` (`{"action":"reset_passcodes_1234","code":"<current_4digit_installer_pin>"}`).
   * If armed and a 4-digit PIN is supplied, queues `[PIN] + 1` to disarm first, then enters installer programming (`[PIN] + 800` if not already in programming), sets the **Installer Code (`*20`)** to `1234`, exits safely via `*99`, and sets the **Master Code (slot `02`)** to `1234` (`1234 + 8 + 02 + 1234`).
   * *(Note: VISTA-20P rejects duplicate codes across user slots, so setting both Installer `*20` and Master `02` to `1234` — and using **Delete Slot** `[Master] + 8 + [03..33] + # + 0` to clear other user slots — is the standard reset procedure).*

---

## 8. Dual-Path Smart Home Integration

### Path A: MQTT Event Bus (`esp_mqtt_client`)
Configured in the Web UI and stored in NVS (`host`, `port`, `username`, `password`, `client_id`, `topic_prefix` default `adthack`):
* **Published State & Telemetry Topics:**
  * `adthack/availability` (`online` / `offline` LWT, retained)
  * `adthack/system/status` (JSON: `state`, `armed_away`, `armed_home`, `armed_night`, `disarmed`, `ready`, `triggered`, `chime`, `ac_power`, `low_battery`, `trouble`, `check`, `bypass`, `line1`, `line2`, `ecp_synced`, retained)
  * `adthack/zone/<1..64>/state` (JSON: `zone`, `state` [`OPEN`/`CLOSED`], `fault`, `bypass`, `alarm`, `check`, `updated_ms`, retained)
  * `adthack/keypad/line1` & `adthack/keypad/line2` (raw 16-char LCD strings, retained)
  * `adthack/event` (non-retained real-time JSON stream of every bus transition, fault/restore, command execution, and `#20` code capture)
* **Subscribed Command Topics:**
  * `adthack/command/arm` (`{"mode":"away"|"home"|"night"|"instant","code":"1234"}` or plain mode string using stored/quick arm)
  * `adthack/command/disarm` (`{"code":"1234"}` or plain 4-digit code)
  * `adthack/command/keypad` (`{"keys":"12341"}` or raw key string including `*`, `#`, `!` for `*+#` chord)
  * `adthack/command/reboot` (`{"installer_entry":false,"duration_ms":5000}` or `1`)

### Path B: Home Assistant Custom Integration (`custom_components/vista_ecp_bridge`)
Provides direct local HTTP communication (`http://<ip>:8080`) with **zero dependency on an MQTT broker**:
* **Authentication & Discovery:** Supports manual IP entry and automatic Zeroconf/mDNS discovery (`_adthack._tcp.local.`), validating the configured API password against `GET /api/status?auth=1` using the `X-API-Password` header.
* **Entities Exposed:**
  * `alarm_control_panel`: Reflects `disarmed`, `armed_home`, `armed_away`, `armed_night`, `triggered`, and `arming`, with `arm_home`, `arm_away`, `arm_night`, and `disarm` actions.
  * `binary_sensor`: Per-zone contact/motion fault sensors (Zones `1–8` defaults + any active discovered expansion zones `9–64`) plus `AC Power` and `ECP Bus Sync` connectivity sensors.
  * `sensor`: `Keypad Line 1`, `Keypad Line 2`, `System Trouble`, `Chime Status`, and `Last Installer Code Readback`.
  * `button`: `Reboot Panel` (`POST /api/reboot`) and `Dump Functions` (`GET /api/function-dump?format=json`, firing a `vista_ecp_bridge_function_dump` event & updating diagnostic attributes).

---

## 9. Build, Test & Flash (`Makefile`)

```bash
make test          # Run host C++17 ECP/backup unit tests + Home Assistant Python tests
make build         # Compile ESP32-C6 firmware into build/esp32c6/
make flash         # Auto-detect ESP32 USB port, flash (with --no-stub fallback), and verify boot
make flash-nostub  # Force --no-stub upload @ 115200 baud (bypasses USB-UART stub RAM checksum 0107)
make monitor       # Open 115200-baud interactive serial console
make backup        # Export persistent NVS config backup to backup/adthack-config-backup.json
make restore       # Restore NVS config backup from backup/adthack-config-backup.json
```

### Wi-Fi OTA Firmware Flashing (`POST /api/ota`)
You can flash a compiled `build/esp32c6/vista_ecp_bridge.ino.bin` over Wi-Fi from the Web UI (**Backup & Restore → Flash Firmware Over Wi-Fi (OTA)**) or via `curl`:
```bash
curl -X POST http://adthack.local:8080/api/ota \
  -H "X-OTA-Password: 12345678FUCKU" \
  -F "firmware=@build/esp32c6/vista_ecp_bridge.ino.bin"
```
