"""Sensor platform for VISTA-20P LCD display lines, chime, and trouble details."""

from __future__ import annotations

from typing import Any

from homeassistant.components.sensor import (
    SensorDeviceClass,
    SensorEntity,
    SensorStateClass,
)
from homeassistant.config_entries import ConfigEntry
from homeassistant.const import EntityCategory, SIGNAL_STRENGTH_DECIBELS_MILLIWATT
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddEntitiesCallback

from .const import DOMAIN
from .coordinator import VistaEcpDataUpdateCoordinator
from .entity import VistaEcpEntity


async def async_setup_entry(
    hass: HomeAssistant,
    entry: ConfigEntry,
    async_add_entities: AddEntitiesCallback,
) -> None:
    """Set up VISTA-20P text and diagnostic sensors."""
    coordinator: VistaEcpDataUpdateCoordinator = hass.data[DOMAIN][entry.entry_id]
    async_add_entities(
        [
            VistaKeypadLineSensor(coordinator, line_num=1),
            VistaKeypadLineSensor(coordinator, line_num=2),
            VistaTroubleStatusSensor(coordinator),
            VistaChimeSensor(coordinator),
            VistaInstallerCodeSensor(coordinator),
            VistaEcpRxFramesSensor(coordinator),
            VistaEcpErrorsSensor(coordinator),
            VistaWifiRssiSensor(coordinator),
        ]
    )


class VistaKeypadLineSensor(VistaEcpEntity, SensorEntity):
    """16-character alpha keypad LCD line."""

    _attr_icon = "mdi:📟"

    def __init__(
        self, coordinator: VistaEcpDataUpdateCoordinator, line_num: int
    ) -> None:
        super().__init__(coordinator, f"keypad_line_{line_num}")
        self._key = f"line{line_num}"
        self._attr_name = f"Keypad Line {line_num}"
        self._attr_icon = "mdi:monitor-dashboard"

    @property
    def native_value(self) -> str:
        return str(self.panel_data.get(self._key, "")).strip()


class VistaTroubleStatusSensor(VistaEcpEntity, SensorEntity):
    """Aggregated human-readable trouble summary (AC, battery, check)."""

    _attr_name = "System Trouble Status"
    _attr_icon = "mdi:shield-alert-outline"

    def __init__(self, coordinator: VistaEcpDataUpdateCoordinator) -> None:
        super().__init__(coordinator, "trouble_summary")

    @property
    def native_value(self) -> str:
        p = self.panel_data
        issues: list[str] = []
        if not p.get("ac_power", True):
            issues.append("NO AC POWER")
        if p.get("low_battery", False):
            issues.append("LOW BATTERY")
        if p.get("check_trouble", False):
            issues.append("CHECK / TAMPER")
        if not p.get("ecp_synced", False):
            issues.append("ECP BUS IDLE")
        return ", ".join(issues) if issues else "OK"

    @property
    def extra_state_attributes(self) -> dict[str, Any]:
        p = self.panel_data
        return {
            "rx_frames": p.get("rx_frames", 0),
            "tx_frames": p.get("tx_frames", 0),
            "mon_frames": p.get("mon_frames", 0),
            "checksum_errors": p.get("checksum_errors", 0),
            "framing_errors": p.get("framing_errors", 0),
            "parity_errors": p.get("parity_errors", 0),
            "collisions": p.get("collisions", 0),
        }


class VistaChimeSensor(VistaEcpEntity, SensorEntity):
    """Current chime mode state."""

    _attr_name = "Chime Mode"
    _attr_icon = "mdi:bell-ring-outline"

    def __init__(self, coordinator: VistaEcpDataUpdateCoordinator) -> None:
        super().__init__(coordinator, "chime_mode")

    @property
    def native_value(self) -> str:
        return "on" if self.panel_data.get("chime", False) else "off"


class VistaInstallerCodeSensor(VistaEcpEntity, SensorEntity):
    """Last #20 installer PIN captured from ECP F7 display frames."""

    _attr_name = "Captured Installer Code"
    _attr_icon = "mdi:key-variant"
    _attr_entity_category = EntityCategory.DIAGNOSTIC

    def __init__(self, coordinator: VistaEcpDataUpdateCoordinator) -> None:
        super().__init__(coordinator, "captured_installer_code")

    @property
    def native_value(self) -> str:
        code = str(self.panel_data.get("captured_installer_code", "")).strip()
        return code if code else "not_captured"


class VistaEcpRxFramesSensor(VistaEcpEntity, SensorEntity):
    """Total valid ECP frames received by the ESP32-C6 bridge."""

    _attr_name = "ECP RX Frames"
    _attr_icon = "mdi:counter"
    _attr_entity_category = EntityCategory.DIAGNOSTIC
    _attr_state_class = SensorStateClass.TOTAL_INCREASING

    def __init__(self, coordinator: VistaEcpDataUpdateCoordinator) -> None:
        super().__init__(coordinator, "ecp_rx_frames")

    @property
    def native_value(self) -> int:
        return int(self.panel_data.get("rx_frames", 0))

    @property
    def extra_state_attributes(self) -> dict[str, Any]:
        p = self.panel_data
        return {
            "tx_frames": p.get("tx_frames", 0),
            "mon_frames": p.get("mon_frames", 0),
            "diag_edges_5s": p.get("diag_edges_5s", 0),
            "diag_min_pulse_us": p.get("diag_min_pulse_us", 0),
            "observed_ecp_addresses": p.get("observed_ecp_addresses", []),
        }


class VistaEcpErrorsSensor(VistaEcpEntity, SensorEntity):
    """Total ECP bus checksum, framing, parity, and collision errors."""

    _attr_name = "ECP Bus Errors"
    _attr_icon = "mdi:alert-circle-outline"
    _attr_entity_category = EntityCategory.DIAGNOSTIC
    _attr_state_class = SensorStateClass.TOTAL_INCREASING

    def __init__(self, coordinator: VistaEcpDataUpdateCoordinator) -> None:
        super().__init__(coordinator, "ecp_bus_errors")

    @property
    def native_value(self) -> int:
        p = self.panel_data
        return (
            int(p.get("checksum_errors", 0))
            + int(p.get("framing_errors", 0))
            + int(p.get("parity_errors", 0))
            + int(p.get("collisions", 0))
        )

    @property
    def extra_state_attributes(self) -> dict[str, Any]:
        p = self.panel_data
        return {
            "checksum_errors": p.get("checksum_errors", 0),
            "framing_errors": p.get("framing_errors", 0),
            "parity_errors": p.get("parity_errors", 0),
            "collisions": p.get("collisions", 0),
            "diag_err_byte_count": p.get("diag_err_byte_count", 0),
        }


class VistaWifiRssiSensor(VistaEcpEntity, SensorEntity):
    """Wi-Fi signal strength (RSSI) reported by the ESP32-C6."""

    _attr_name = "Wi-Fi Signal"
    _attr_device_class = SensorDeviceClass.SIGNAL_STRENGTH
    _attr_native_unit_of_measurement = SIGNAL_STRENGTH_DECIBELS_MILLIWATT
    _attr_entity_category = EntityCategory.DIAGNOSTIC
    _attr_state_class = SensorStateClass.MEASUREMENT

    def __init__(self, coordinator: VistaEcpDataUpdateCoordinator) -> None:
        super().__init__(coordinator, "wifi_rssi")

    @property
    def native_value(self) -> int | None:
        rssi = self.network_data.get("rssi")
        return int(rssi) if rssi is not None else None
