# VISTA-20P / ADT Panel ↔ ESP32-C6 (`adthack`) Wiring Guide

> [!WARNING]
> **Mandatory Pre-Flight Voltage Check (Do This Before Connecting ESP32 `5V`):**
> 1. Leave the **ESP32-C6 disconnected** while wiring **VISTA Terminal 4 (`AUX -`)** and **Terminal 5 (`AUX +12V`)** to the **LM2596 (`HW-411`)** `IN-` and `IN+` pads.
> 2. Measure `OUT+` to `OUT-` with a multimeter and turn the brass `W103` trimpot counter-clockwise until output reads **`5.00V ± 0.05V DC`** *before* connecting `OUT+` to the ESP32-C6 `5V` pin.
> 3. **Common Ground Required:** VISTA Terminal 4 (`AUX -`), LM2596 `IN-`/`OUT-`, `2N3904` Emitter (`Pin 1`), Relay `GND`, and ESP32-C6 `GND` must all share a single common ground bus.

---

## 1. Visual Wiring Schematic & `2N3904` Pinout

![VISTA-20P to ESP32-C6 Wiring Schematic](./wiring.svg)

---

## 2. Which Wire Goes Where (Signal & Power Flowchart)

```mermaid
flowchart LR
  subgraph PANEL["Honeywell VISTA-20P / ADT Brain (SAVS20P5)"]
    T12["Term 1 & 2<br/>16.5V AC Power"]
    T5["Term 5: AUX + (RED)<br/>+12.0V–13.8V DC"]
    T4["Term 4: AUX − (BLACK)<br/>Common System GND"]
    T7["Term 7: DATA OUT (YELLOW)<br/>Panel TX (12V, 4800 8E2)"]
    T6["Term 6: DATA IN (GREEN)<br/>Panel RX / Keypad TX (12V)"]
  end

  subgraph STAGE["Inline Conditioning & Level-Shifting"]
    RLY["5V SPDT Relay<br/>COM & NC inline with Power"]
    BUCK["LM2596 Buck (HW-411)<br/>Trim W103 to 5.00V DC!"]
    GND_BUS(("Common GND<br/>Star / Bus"))
    R_RX["47kΩ Resistor<br/>(0.22 mA ESD clamp)"]
    R_MON["47kΩ Resistor<br/>(Keypad TX sniffer)"]
    R_BASE["1kΩ Base Resistor"]
    Q1["2N3904 NPN Transistor<br/>1=Emitter · 2=Base · 3=Collector"]
  end

  subgraph ESP["ESP32-C6 Dual USB-C Bridge (adthack)"]
    P_REB["GPIO 6 — Panel Reboot<br/>(Active-HIGH, 5000 ms)"]
    P_5V["5V Pin — Power In"]
    P_GND["GND Pin — Ground"]
    P_RX["GPIO 4 — ECP RX<br/>(invert_rx = true)"]
    P_MON["GPIO 10 — ECP Monitor<br/>(invert_mon = false)"]
    P_TX["GPIO 5 — ECP TX<br/>(invert_tx = true)"]
    P_LED["GPIO 8 — Onboard WS2812<br/>Blue=Idle · Green=Sync · Red=Err"]
  end

  P_REB -->|"3.3V Trigger"| RLY
  RLY -.->|"NC Contact"| T12
  T5 -->|"+12V DC"| BUCK
  BUCK -->|"+5.00V DC (Calibrated)"| P_5V
  T4 === GND_BUS
  GND_BUS === BUCK
  GND_BUS === P_GND
  GND_BUS ===|"Pin 1 (Emitter)"| Q1
  T7 -->|"Yellow Wire"| R_RX --> P_RX
  T6 -->|"Green Branch A"| R_MON --> P_MON
  P_TX --> R_BASE -->|"Pin 2 (Base)"| Q1
  Q1 -->|"Pin 3 (Collector) Open-Collector Pull-Down"| T6
```

---

## 3. Step-by-Step Bench & Panel Checklist

Work through these connections in order with panel AC + battery power disconnected during wiring (except step 2 when calibrating the unplugged LM2596):

| Step | Check | From (Source) | Inline Component | To (Destination) | Signal / Polarity Notes |
| :---: | :---: | :--- | :--- | :--- | :--- |
| **1** | - [ ] | VISTA **Terminal 4** (`AUX -` Black) | Direct wire | **LM2596 `IN-`** | Establishes Common DC Ground |
| **2** | - [ ] | VISTA **Terminal 5** (`AUX +` Red) | Direct wire | **LM2596 `IN+`** | `+12V–13.8V DC`; **power up & trim `OUT+` to `5.00V` before step 9!** |
| **3** | - [ ] | **LM2596 `OUT-`** (Common GND) | Direct / bus bar | **ESP32-C6 `GND`** + **`2N3904` Pin 1 (`Emitter`)** + **Relay `GND`** | All grounds must be tied together |
| **4** | - [ ] | VISTA **Terminal 7** (`Yellow`) | **1× `47kΩ` resistor** | **ESP32-C6 `GPIO 4`** (`ECP RX`) | Panel TX $\rightarrow$ ESP RX (`4800 8E2`, `invert_rx = true`) |
| **5** | - [ ] | VISTA **Terminal 6** (`Green`) | **1× `47kΩ` resistor** | **ESP32-C6 `GPIO 10`** (`ECP Monitor`) | Passively monitors physical / ADT keypad keypresses |
| **6** | - [ ] | **ESP32-C6 `GPIO 5`** (`ECP TX`) | **1× `1kΩ` resistor** | **`2N3904` Pin 2 (`Base`)** | Inverted UART TX (`invert_tx = true`: idle `LOW` keeps transistor OFF) |
| **7** | - [ ] | **`2N3904` Pin 3 (`Collector`)** | Direct wire | VISTA **Terminal 6** (`Green`) | Pulls Green bus to `GND` during keypad reply slots without back-feeding 12V |
| **8** | - [ ] | **ESP32-C6 `GPIO 6`** (`Reboot`) | Direct wire | **5V SPDT Relay `IN`** (`COM`/`NC` inline with Panel Power) | Optional hardware power-cycle for 50-second `*`+`#` (`0x0D`) installer entry |
| **9** | - [ ] | **LM2596 `OUT+`** (**verified `5.00V`**) | Direct wire | **ESP32-C6 `5V`** | Connect **last** after confirming `5.00V ± 0.05V` on multimeter |

---

## 4. `2N3904` Physical Leg Orientation (`TO-92`)

Hold the **`2N3904`** plastic package with the **flat face pointing toward you** and the **3 metal leads pointing down**:

1. **Left Lead (`Pin 1` — Emitter):** Connect to **Common `GND`** (VISTA Terminal 4).
2. **Middle Lead (`Pin 2` — Base):** Connect through **`1kΩ` resistor** to **ESP32-C6 `GPIO 5`**.
3. **Right Lead (`Pin 3` — Collector):** Connect directly to **VISTA Terminal 6 (`Green`)**.

---

## 5. Onboard Status LED Verification (`GPIO 8` WS2812)

Once powered on, check the ESP32-C6 onboard RGB LED (and `http://adthack.local:8080/wiring`):

| LED Indication | Meaning | What to Check |
| :--- | :--- | :--- |
| **Flashing Blue (`1 Hz`)** | Booted & waiting for ECP frames | Normal when bench-testing unplugged; if wired to panel, check **Term 7 Yellow $\rightarrow$ `47kΩ` $\rightarrow$ `GPIO 4`** and **Term 4 Common `GND`** |
| **Solid 50% Green** | **Good ECP Sync** | Valid checksum-verified `F7`/`F6` frames actively decoding at `4800 8-E-2` |
| **Flashing Red (`4 Hz`)** | Framing / Parity / Bus Collision | Check `2N3904` E/B/C leg order, verify `invert_rx = true` & `invert_tx = true`, and check loose terminal screws |
