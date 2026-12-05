---
created: 2026-12-04
updated: 2026-12-04
type: improvement
status: open
priority: high
epic: vista-esp-bridge
labels: [mqtt, ha]
---

# Enable MQTT event bus for sub-100ms HA zone updates

## Description

Configure MQTT broker credentials on adthack.local so zone faults (e.g. Zone 10 flickers) push immediately instead of waiting for 3s HTTP polling.
