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

# Wi-Fi AP adt-hack, mDNS alias, and router hostname configuration

## Description

Implement network provisioning and hostname discovery on the ESP32-C6:

### Functional Details
- **Default Provisioning AP:**
  - Fall back to an open Wi-Fi AP with SSID `adt-hack` when no configured Wi-Fi network is available or connection fails.
  - Run captive portal / web server on the AP for Wi-Fi station setup.
- **Station Mode & Router Identification:**
  - Set device DHCP hostname explicitly to `adthack` so the home router displays the name `adthack` next to the ESP32's MAC address in the client list.
  - Save SSID and PSK to non-volatile storage (NVS) for automatic reconnection.
- **mDNS Service:**
  - Register mDNS service answering to `adthack.local`.
  - HTTP web service advertised on port `8080` (`http://adthack.local:8080`).
  - Add port 80 redirect to port 8080 for convenience when navigating by bare IP or local domain.

## Acceptance Criteria
- [x] Device broadcasts `adt-hack` AP on first boot or when unconfigured.
- [x] Device successfully connects to user's Wi-Fi network with credentials persisted to NVS.
- [x] Router DHCP client list displays hostname `adthack` with its MAC address.
- [x] `http://adthack.local:8080` resolves cleanly over mDNS on the local LAN.

## Comments

### 2026-11-29T19:06:55Z · @agent

Session handoff — implementation started. network_mgr.h includes fallback AP adt-hack, persisted station credentials through ConfigStore, DHCP hostname adthack, mDNS adthack.local, and HTTP port-8080 setup. It also includes captive-DNS/portal support. Remaining validation: real-device STA reconnect, AP fallback timing, router DHCP hostname visibility, mDNS resolver behavior across platforms, and port-80 redirect. Config export/import should also include Wi-Fi SSID and hostname settings.

### 2026-11-29T20:12:30Z · @agent

Verified on physical ESP32-C6 (MAC 40:4C:CA:55:6C:CC, COM6): fallback open AP adt-hack starts at 192.168.4.1:8080, mDNS responder starts for adthack.local:8080, port 80 -> :8080 HTTP 302 redirector runs on / and wildcard paths, and Wi-Fi/hostname NVS persistence + CRC32 backup/restore survived hardware reboot. Ready for user to join home Wi-Fi via http://192.168.4.1:8080 to verify router DHCP adthack lease and LAN mDNS resolution.

## Resolution

### 2026-11-29T21:22:00Z · @agent

Fixed IEEE 802.11 SoftAP beacon DTIM=2 / CSA=3 bug in Arduino ESP32 3.3.8 so adt-hack broadcasts cleanly, enabled mDNS IPv4 announce on SoftAP + STA netifs, connected ESP32-C6 (MAC 40:4C:CA:55:6C:CC, hostname adthack) to LLamaNet_2.4Gigafurs (192.168.1.168) with NVS persistence surviving firmware re-flash, and verified http://adthack.local -> :8080 redirect + Home Assistant _adthack._tcp.local. Zeroconf auto-discovery on LAN.
