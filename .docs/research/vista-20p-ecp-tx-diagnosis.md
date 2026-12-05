# VISTA-20P (`SAVS20P5`) ECP TX & Wiring Diagnosis Report

**Date:** 2026-12-05
**Device:** `adthack` (`ESP32-C6`, MAC `40:4C:CA:55:6C:CC`, IP `192.168.1.168:8080`)
**Target Panel:** Honeywell/Ademco VISTA-20P (`SAVS20P5` / `WA3000-9.12`)

---

## 1. Summary

- **ECP RX (`Port 7 Yellow → 47kΩ → GPIO 4`) works:** Panel status frames (`F7`), expander/bus frames (`F8`/`F9`/`F0`), and Home Assistant integration (`vista_ecp_bridge`, 22+ entities at `http://192.168.1.114:8123`) operate reliably.
- **ECP TX (`GPIO 5 → 1kΩ → 2N3904 → Port 6 Green`) is verified electrically, but the VISTA-20P never issues an `F6` poll (`tx_frames: 0`):** Combined with `Port 6` measuring `0V` when completely unloaded, the panel's `Port 6` (`DATA IN`) receiver input appears damaged/non-functional on this board.

---

## 2. What We Tried & Observed

### A. Initial Hardware & Bus State
1. **Home Assistant & ESP32-C6 connectivity:** Verified `vista_ecp_bridge` loaded on Home Assistant (`entry_id: 01M8MJVC889K1QJBW4J9SWKZGZ`) and `adthack.local:8080` reachable.
2. **Active trouble & chime cause:** `/api/history` showed the panel cycling `SYSTEM LO BAT` (backup battery disconnected), `CHECK 103 LngRng / Radio 0000` (disconnected/unregistered CellGuard LRR), and `FAULT 100 RF / RECEIVER` (no RF receiver), with `chime: true` in panel EEPROM.
3. **Phantom `Zone 10` observation:** `parseTwoDigitAfterKeyword` in `firmware/vista_ecp_bridge/ecp_protocol.cpp` reads the first two digits of `FAULT 100` and `CHECK 103`, mapping them to `Zone 10`.
4. **Sliding door contact:** Confirmed to be a wired magnetic reed switch; panel reports `DISARMED CHIME | Ready to Arm`, indicating either a stuck reed switch, strapped 2kΩ resistor, or disconnected/taped-off cable in the panel box.

### B. Boot & Live Hardware Wiring Self-Test
Added an automatic boot (`3.5s` after startup) and on-demand (`POST /api/selftest`) wiring self-test in `firmware/vista_ecp_bridge/ecp_hardware.h`, `web_server.h`, and `web_ui.h`:
- **Initial result:** `RX: PASS`, `ECP Sync: PASS`, `MON (GPIO 10): FAIL (mon_idle_level: 0)`, `TX Loopback: FAIL (Green already LOW)`.
- **Isolation steps:**
  1. Moved `GPIO 10` (`47kΩ`) from Vista `Port 10` to `Port 6` (`Green`).
  2. Removed the ADT CellGuard/LRR board from the ECP bus.
  3. Measured `Port 6` to `Port 4 (GND)` completely unloaded: **`0V`** (no internal pull-up present on `Port 6`).
  4. Added a **`2kΩ` pull-up resistor** between `Port 5 (+12V)` and `Port 6`: `MON (GPIO 10)` immediately flipped to **`PASS`** (`mon_idle_level: 1`).
  5. Reconnected the `2N3904` transistor (`Emitter → GND`, `Base → 1kΩ → GPIO 5`, `Collector → Port 6`): `/api/selftest` reported **`all_ok: true` (`ALL WIRING CHECKS PASSED`)**, confirming `GPIO 5 → 2N3904 → Port 6` pulls `Port 6` `LOW` cleanly and `GPIO 10` reads it back.

### C. ECP Poll-Request & TX Attempts
With `all_ok: true` on hardware wiring, we tested keypad transmission (`6321800` queued):
1. **UART `{0xFF, 0xFF, 0xFD}` poll request:** `tx_frames` remained `0`. (UART `8E2` start/parity bits on `0xFF` also pull Green `LOW` during Groups 0 and 1.)
2. **`UART_BREAK` / `UART_FRAME_ERR` + Group-2 (`4.6 ms`) pulse (`keypad_addr: 17` and `16`):** `522` edges sent on Green (`mon_detail` edge count), `tx_frames` remained `0`.
3. **Microsecond Yellow-wire capture (`GET /api/bus-timing`):** Captured exact waveform on `GPIO 4` (`63,419 µs` idle → `4,102 µs` sync pulse → `830 µs` window → next frame).
4. **`100 µs` delay / `400 µs` pulse inside the `830 µs` window (`keypad_addr: 16`):** `300` edges sent on Green, `tx_frames` remained `0`.

---

## 3. Conclusions & Next Options

1. **ESP32-C6 bridge & wiring are healthy:** `RX`, `MON`, and `2N3904` `TX` loopback all pass `/api/selftest`.
2. **Read-only monitoring works:** Zone states, trouble flags, LCD text, and Home Assistant entities update normally via `Port 7` (`RX`).
3. **To enable TX (arm/disarm/programming):** Test with a physical Honeywell keypad on `4, 5, 6, 7` (to confirm whether `Port 6` on this `SAVS20P5` PCB is dead) or swap the VISTA-20P mainboard.
