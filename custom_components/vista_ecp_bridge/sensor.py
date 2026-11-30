"""Sensor platform for VISTA-20P LCD display lines, chime, and trouble details."""

from __future__ import annotations

from typing import Any

from homeassistant.components.sensor import SensorEntity
from homeassistant.config_entries import ConfigEntry
from homeassistant.const import EntityCategory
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
