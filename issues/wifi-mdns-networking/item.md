---
status: in-progress
type: feature
priority: normal
created: 2026-11-29
updated: 2026-11-29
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
- [ ] Device broadcasts `adt-hack` AP on first boot or when unconfigured.
- [ ] Device successfully connects to user's Wi-Fi network with credentials persisted to NVS.
- [ ] Router DHCP client list displays hostname `adthack` with its MAC address.
- [ ] `http://adthack.local:8080` resolves cleanly over mDNS on the local LAN.

## Comments

### 2026-11-29T19:06:55Z · @agent

Session handoff — implementation started. network_mgr.h includes fallback AP adt-hack, persisted station credentials through ConfigStore, DHCP hostname adthack, mDNS adthack.local, and HTTP port-8080 setup. It also includes captive-DNS/portal support. Remaining validation: real-device STA reconnect, AP fallback timing, router DHCP hostname visibility, mDNS resolver behavior across platforms, and port-80 redirect. Config export/import should also include Wi-Fi SSID and hostname settings.
