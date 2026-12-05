# is-my-home-secure

A small, honest pentest harness for assessing an **ADT Command 7"** alarm panel
(built on the Qolsys IQ platform) using a Mac + an **ESP32-C6 running SharkOS**
(2× CC1101, LoRa 915, NFC). Scripts run on the Mac and drive the ESP32 over BLE.

> **ESP32-C6 VISTA-20P / ADT ECP Bridge:** See **[`wiring.md`](./wiring.md)** (flowchart + [`wiring.svg`](./wiring.svg) schematic + bench checklist) and **[`adt_esp.md`](./adt_esp.md)** (full architecture, `Makefile` build/flash, MQTT, and Home Assistant `vista_ecp_bridge` integration).

> Scope: this is for testing **your own panel, which you physically possess and
> which is off the network**. It is a defensive assessment of owned equipment.

> **Dependency:** this harness **requires [SharkOS](../SharkOS)** running on the
> ESP32 — every script talks to SharkOS's BLE command interface and does nothing
> on its own. SharkOS must be flashed, powered, and advertising over BLE (and not
> already connected to the SharkOS phone app). This repo does **not** modify
> SharkOS; it only drives its existing interface. Host side needs Python 3 with
> `bleak` and `pyserial`.

## The threat model (read this first)

The Command 7" uses **PowerG** sensors: 902–928 MHz, frequency-hopping,
AES-128, two-way, with built-in jam detection. That combo defeats replay and
spoofing **by design**. So the realistic ways past this panel are, in order:

1. **Default access codes** — installer `1111`, dealer `2222`, master `1234`.
   Highest impact, needs no radio. → `checklist.md` §1.
2. **Legacy sensors** — if any 319.5 / 345 / 433 MHz non-PowerG sensors are
   paired, they're often fixed-code and **replayable**. → `survey_rf.py`,
   `capture_sensor.py`, `replay_test.py`.
3. **RF jamming / suppression** — any RF system can be drowned out; the defense
   is detection + supervision, which are **settings you verify**, not something
   you prove by (illegally) jamming. → `checklist.md` §2.
4. **Bluetooth disarm** — proximity disarm is a wireless path in. → `recon_ble.py`.
5. **Wi-Fi / provisioning AP exposure.** → `recon_wifi.py`.
6. **Crash-and-smash, comms path, firmware age.** → `checklist.md`.

## One straight answer on jamming

This repo **does not** include a jammer and I won't build one. Operating an RF
jammer is a federal crime (47 U.S.C. §333 / FCC) even on your own property, and
it's the wrong tool anyway: whether a jamming burglar sets off your alarm is
determined by the panel's **jam-detection and supervision settings**, which you
check directly in `checklist.md` §2. That gives you the real answer without
anyone transmitting illegally.

## Setup

```bash
cd is-my-home-secure
python3 -m venv .venv
./.venv/bin/pip install bleak pyserial
```

Power the ESP32 with SharkOS and make sure it's **advertising over BLE and not
already connected to the SharkOS phone app** (one BLE central at a time).

Smoke-test the link:
```bash
./.venv/bin/python sharkos_client.py --seconds 5
```

## Run order

| Step | Command | Transmits? |
|------|---------|-----------|
| 1. Link check | `python sharkos_client.py` | no |
| 2. RF survey (idle, then while tripping a door) | `python survey_rf.py --dwell 4` | no |
| 3. Capture a flagged band | `python capture_sensor.py --band 345.0 --mod ASK` | no |
| 4. BLE recon | `python recon_ble.py` then `--enumerate <addr>` | no |
| 5. Wi-Fi recon | `python recon_wifi.py` | no |
| 6. Config/physical audit | work through `checklist.md` | no |
| 7. *(only if a fixed-code sensor was found)* replay test | `python replay_test.py ... --i-own-this-panel` | **yes** |

Everything except step 7 is receive-only. Step 7 is gated behind an explicit
ownership flag and should be done with the panel in test mode / watched live.

## Files

- `sharkos_client.py` — BLE transport to the SharkOS device (service
  `4fafc201-…`, write char `2a73f2c0-…`, notify char `3a2743a1-…`).
- `shark_proto.py` — decodes the device's framed protobuf `RadioSignal`
  telemetry and JSON status; no third-party protobuf dependency.
- `survey_rf.py` — passive sub-GHz energy survey across the panel's bands.
- `capture_sensor.py` — captures a sensor/fob and classifies fixed-code vs
  rolling/encrypted.
- `recon_ble.py` — passive BLE scan + read-only GATT enumeration.
- `recon_wifi.py` — passive Wi-Fi scan for a panel provisioning AP.
- `replay_test.py` — **active** replay against your own panel (gated).
- `checklist.md` — the config/physical audit (where most real findings live).
- `results/` — JSON output from the scans (created on first run).

## Honest limitations

- **CC1101 packet-mode capture of OOK/ASK sensors is approximate**, not a
  bit-perfect demodulation. Repeated identical captures are still strong
  evidence of a fixed code, but for rigorous decoding use **rtl_433 + an
  RTL-SDR** or a **Flipper Zero** on the frequency `survey_rf.py` points you to.
- **PowerG and Z-Wave will not decode** with the CC1101 here — that's expected
  and is a *good* sign (hopping + encryption), not a broken capture.
- This harness tests the **wireless + config** surface. It does not test the
  cellular radio, the monitoring-center phone chain (do that with a scheduled
  live test), or the vendor's firmware signing.

## SharkOS

SharkOS lives in a sibling directory and is **not modified** by this project —
these scripts only talk to its existing BLE command interface. Its own
jamming/"disruptor" features are deliberately disabled; this repo keeps it that
way.
