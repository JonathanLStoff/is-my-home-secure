# Panel configuration & physical audit — ADT Command 7" (Qolsys IQ platform)

The radio scripts in this repo test the *wireless* attack surface. But several
of the highest-impact weaknesses on these panels are **configuration**, not
radio — and you verify them by hand on the panel, with nothing transmitting.
Work through this with the panel in front of you.

Mark each: ✅ OK / ⚠️ FIX / ❓ unknown.

---

## 1. Access codes (highest impact, zero radio needed)

A burglar who knows a default code doesn't need to defeat any sensor.

- [ ] **Installer code is NOT the default `1111`.** Settings → Advanced
      Settings → enter code. If `1111` opens installer programming, change it.
      (Installer access can disable zones, sensors, and chime.)
- [ ] **Dealer code is NOT the default `2222`.**
- [ ] **Master/user code is NOT the default `1234`** and isn't a guessable
      PIN (birthday, 0000, 1234, address).
- [ ] **No shared "one code for everyone."** Give each person their own user
      code so one can be revoked without re-coding the house.
- [ ] **Duress code is set** (a code that disarms but silently signals the
      monitoring center) — and is different from the normal code.
- [ ] **Old installer/cleaner/guest codes removed.**

## 2. RF jam resistance (this is the answer to "can they jam it?")

PowerG (902–928 MHz) is frequency-hopping + AES-128 and hard to spoof, but any
RF system can be *jammed* (drowned out). The panel's defense is **detection +
supervision**, which are settings — verify them instead of (illegally) jamming:

- [ ] **RF Jam Detection is ENABLED** in installer settings. With it on, a
      sustained jam raises a tamper/trouble and (if monitored) reports it.
- [ ] **Sensor supervision is ON with a short window.** Each wireless sensor
      should check in periodically; if one goes silent (jammed, removed, or
      battery pulled) past the window, the panel should raise a "sensor
      failure." Shorter window = faster detection of a suppressed sensor.
- [ ] **The panel reports jam/supervision/tamper events to monitoring**, not
      just a local beep. A local-only alert does nothing if no one is home.
- [ ] Prefer **PowerG** sensors over any legacy ones (see §4).

> Want to *empirically* confirm jam detection fires? Do it the legal way: use
> the panel's/installer's built-in RF or walk-test diagnostics, or test in a
> proper RF-shielded enclosure. Operating an RF jammer "to test" is illegal
> under 47 U.S.C. §333 even on your own property — don't, and this repo ships
> no jammer.

## 3. Communication path (don't let them cut the line)

- [ ] **Dual-path reporting (cellular + Wi-Fi/Ethernet) is active**, so cutting
      Wi-Fi/power doesn't blind the system. You said it's currently on neither
      — a monitored panel needs at least one working path to actually summon
      help. Confirm what the real deployment will use.
- [ ] **Cellular/comms supervision** alerts if the path is lost.
- [ ] **Battery backup present and healthy** (panel survives power cut).
- [ ] **AC-power-loss and low-battery events report to monitoring.**

## 4. Sensors

- [ ] **Inventory every wireless sensor**: PowerG vs legacy (319.5 / 345 /
      433 MHz). Use `survey_rf.py` + `capture_sensor.py` to find legacy ones.
- [ ] **Replace any FIXED-CODE legacy sensor** found by `capture_sensor.py`
      with an encrypted PowerG sensor. Fixed-code = capture-and-replay.
- [ ] **Entry/exit delay isn't excessively long** (long delay = more time to
      find and smash the panel before it reports — "crash and smash").
- [ ] **Tamper switches enabled** on panel and sensors (opening the case
      alarms).

## 5. "Crash and smash" / panel protection

- [ ] **Panel reports the alarm fast** (ideally the panel signals an alarm is
      *pending* at entry, so smashing it during the entry delay still reports).
      Qolsys/ADT support this; confirm it's enabled with monitoring.
- [ ] **Panel is mounted out of easy reach / sight** of entry points.
- [ ] **Siren is loud and ideally a second siren exists** elsewhere.

## 6. Bluetooth / Wi-Fi / network

- [ ] **"Bluetooth disarm" is OFF** unless you truly want proximity disarm;
      proximity-only disarm is weaker than a code. (`recon_ble.py` checks.)
- [ ] **Panel is not broadcasting a setup/provisioning Wi-Fi AP.**
      (`recon_wifi.py` checks.)
- [ ] When it *is* put on Wi-Fi: put it on a **segmented IoT VLAN/guest
      network**, not the main LAN, and change any default panel web/app
      password.

## 7. Firmware / software ("older OS")

- [ ] **Check the software version**: Settings → About. You mentioned an older
      OS — older Qolsys/Command builds have known fixed vulnerabilities.
- [ ] **Update to the current signed firmware** before relying on it. An
      offline panel can't pull updates — plan how it will get patched.
- [ ] **Confirm updates are signed/verified** (vendor-controlled; you can't
      really test this yourself, but know it's the vendor's job).

## 8. Monitoring & response

- [ ] **You know whether it will be professionally monitored** or self-
      monitored. Right now it's on no path, so it can't call anyone.
- [ ] **Account passphrase/verbal code set** with the monitoring company (stops
      someone cancelling a real alarm by phone).
- [ ] **Test the full chain** once live: trip a sensor → alarm → monitoring
      center actually calls. Do a scheduled test so no real dispatch happens.

## 9. Patch posture & known CVEs (the non-jamming attacker)

An offline panel **cannot pull OTA updates**, so it is very likely behind. Known,
published vulnerabilities that bear directly on "can an attacker change settings
or mess with the sensors without jamming" — applicability depends on your exact
model + firmware version (read it: Settings → About):

- [ ] **CVE-2024-0242** — IQ Panel 4 / IQ4 Hub software **before 4.4.2**:
      *unauthorized access to settings* (CWE-200, CVSS 7.3). Directly a
      settings-change risk. Fix: update to **4.4.2+**. (JCI-PSA-2024-03 /
      CISA ICSA-24-039-01.)
- [ ] **PowerG crypto cluster (2025)** — CVE-2025-61738 (cleartext key material
      at pairing), CVE-2025-61739 (nonce/key reuse), CVE-2025-26379 (weak PRNG),
      CVE-2025-61740 (origin-validation / packet injection). An attacker in RF
      range can capture the pairing exchange and then **inject/replay valid
      frames** → false alarms, **masked intrusions, disabled sensors, and
      overwritten configuration** — *without jamming*. This is the real answer to
      "could an attacker do something to the sensors besides jamming": **yes, if
      unpatched.** Fixes: IQ Panel 4 → **4.6.1** (or 4.6.1i); PowerG+ devices →
      **v53.05+**. IQ Panel 2/2+/Hub are **end-of-life with no fix** → replace
      with a patched IQ Panel 4. (JCI-PSA-2025-01 / CISA ICSA-25-350-02.)
      - [ ] Interim mitigation per the vendor: **enter the sensor PIN in the PIN
            field during enrollment**, and restrict pairing to a technician.
- [ ] **CVE-2015-6032 / 6033** — only relevant on the original IQ Panel on
      ancient firmware (<1.5.1): hardcoded key + unsigned-update acceptance.
- [ ] **Confirm the installed version against the fixes above**, then get the
      panel onto a path that can actually receive the update (it can't patch
      itself offline).

> Note: the CC1101 rig in this repo **cannot** demodulate PowerG (FHSS + crypto),
> so it cannot empirically reproduce the PowerG spoofing attack. Validating that
> requires an SDR + the researchers' tooling, or simply patching to the fixed
> versions. This repo's radio scripts cover the *legacy* bands, where replay is
> testable.

---

### Priority order if you only do a few things
1. Change default installer (`1111`), dealer (`2222`), master (`1234`) codes.
2. Enable RF jam detection + sensor supervision + report-to-monitoring.
3. Replace any fixed-code legacy sensors with PowerG.
4. Get at least one reporting path (cellular) live and supervised.
5. Update the firmware.
