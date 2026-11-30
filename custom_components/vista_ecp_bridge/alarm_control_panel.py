"""Alarm Control Panel platform for VISTA-20P & ADT ECP Bridge."""

from __future__ import annotations

from typing import Any

from homeassistant.components.alarm_control_panel import (
    AlarmControlPanelEntity,
    AlarmControlPanelEntityFeature,
    AlarmControlPanelState,
    CodeFormat,
)
from homeassistant.config_entries import ConfigEntry
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddEntitiesCallback

from .const import DOMAIN
from .coordinator import VistaEcpDataUpdateCoordinator
from .entity import VistaEcpEntity

_STATE_MAP: dict[str, AlarmControlPanelState] = {
    "disarmed": AlarmControlPanelState.DISARMED,
    "armed_home": AlarmControlPanelState.ARMED_HOME,
    "armed_stay": AlarmControlPanelState.ARMED_HOME,
    "armed_away": AlarmControlPanelState.ARMED_AWAY,
    "armed_night": AlarmControlPanelState.ARMED_NIGHT,
    "triggered": AlarmControlPanelState.TRIGGERED,
}


async def async_setup_entry(
    hass: HomeAssistant,
    entry: ConfigEntry,
    async_add_entities: AddEntitiesCallback,
) -> None:
    """Set up the VISTA-20P Alarm Control Panel entity."""
    coordinator: VistaEcpDataUpdateCoordinator = hass.data[DOMAIN][entry.entry_id]
    async_add_entities([VistaEcpAlarmControlPanel(coordinator)])


class VistaEcpAlarmControlPanel(VistaEcpEntity, AlarmControlPanelEntity):
    """Representation of the VISTA-20P / ADT Partition 1 alarm panel."""

    _attr_name = "Alarm Panel"
    _attr_code_format = CodeFormat.NUMBER
    _attr_code_arm_required = False
    _attr_supported_features = (
        AlarmControlPanelEntityFeature.ARM_HOME
        | AlarmControlPanelEntityFeature.ARM_AWAY
        | AlarmControlPanelEntityFeature.ARM_NIGHT
    )

    def __init__(self, coordinator: VistaEcpDataUpdateCoordinator) -> None:
        super().__init__(coordinator, "alarm_panel")

    @property
    def alarm_state(self) -> AlarmControlPanelState | None:
        panel = self.panel_data
        if panel.get("triggered") or panel.get("fire_alarm"):
            return AlarmControlPanelState.TRIGGERED
        raw_state = str(panel.get("state", "disarmed")).lower()
        return _STATE_MAP.get(raw_state, AlarmControlPanelState.DISARMED)

    @property
    def extra_state_attributes(self) -> dict[str, Any]:
        panel = self.panel_data
        data = self.coordinator.data or {}
        return {
            "ready": panel.get("ready", False),
            "ecp_synced": panel.get("ecp_synced", False),
            "chime": panel.get("chime", False),
            "ac_power": panel.get("ac_power", True),
            "low_battery": panel.get("low_battery", False),
            "check_trouble": panel.get("check_trouble", False),
            "bypass": panel.get("bypass", False),
            "in_programming": panel.get("in_programming", False),
            "line1": panel.get("line1", ""),
            "line2": panel.get("line2", ""),
            "led_state": data.get("led_state", ""),
            "captured_installer_code": panel.get("captured_installer_code", ""),
        }

    async def async_alarm_disarm(self, code: str | None = None) -> None:
        await self.coordinator.client.async_disarm(code or "")
        await self.coordinator.async_request_refresh()

    async def async_alarm_arm_home(self, code: str | None = None) -> None:
        await self.coordinator.client.async_arm_home(code or "")
        await self.coordinator.async_request_refresh()

    async def async_alarm_arm_away(self, code: str | None = None) -> None:
        await self.coordinator.client.async_arm_away(code or "")
        await self.coordinator.async_request_refresh()

    async def async_alarm_arm_night(self, code: str | None = None) -> None:
        await self.coordinator.client.async_arm_night(code or "")
        await self.coordinator.async_request_refresh()
