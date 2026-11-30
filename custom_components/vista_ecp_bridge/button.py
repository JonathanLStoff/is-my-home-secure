"""Button platform for VISTA-20P panel reboot and function dump actions."""

from __future__ import annotations

from typing import Any

from homeassistant.components.button import ButtonDeviceClass, ButtonEntity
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
    """Set up Reboot Panel and Dump Functions buttons."""
    coordinator: VistaEcpDataUpdateCoordinator = hass.data[DOMAIN][entry.entry_id]
    async_add_entities(
        [
            VistaRebootPanelButton(coordinator, installer_entry=False),
            VistaRebootPanelButton(coordinator, installer_entry=True),
            VistaDumpFunctionsButton(coordinator),
        ]
    )


class VistaRebootPanelButton(VistaEcpEntity, ButtonEntity):
    """Button triggering the GPIO 6 VISTA-20P power-cycle relay."""

    _attr_device_class = ButtonDeviceClass.RESTART
    _attr_entity_category = EntityCategory.CONFIG

    def __init__(
        self, coordinator: VistaEcpDataUpdateCoordinator, installer_entry: bool
    ) -> None:
        suffix = "reboot_panel_installer" if installer_entry else "reboot_panel"
        super().__init__(coordinator, suffix)
        self._installer_entry = installer_entry
        self._attr_name = (
            "Reboot Panel (*+# Installer Recovery)"
            if installer_entry
            else "Reboot Panel"
        )

    async def async_press(self) -> None:
        await self.coordinator.client.async_reboot_panel(
            installer_entry=self._installer_entry
        )
        await self.coordinator.async_request_refresh()


class VistaDumpFunctionsButton(VistaEcpEntity, ButtonEntity):
    """Button fetching full function capability dump and emitting HA event."""

    _attr_name = "Dump Functions"
    _attr_icon = "mdi:file-export-outline"
    _attr_entity_category = EntityCategory.DIAGNOSTIC

    def __init__(self, coordinator: VistaEcpDataUpdateCoordinator) -> None:
        super().__init__(coordinator, "dump_functions")

    @property
    def extra_state_attributes(self) -> dict[str, Any]:
        dump = self.coordinator.last_function_dump
        if not dump:
            return {"dumped": False}
        return {
            "dumped": True,
            "firmware_version": dump.get("firmware_version", ""),
            "current_state": dump.get("arm_disarm_capabilities", {}).get(
                "current_state", ""
            ),
            "captured_installer_code": dump.get("passcode_management", {}).get(
                "captured_installer_code", ""
            ),
            "zone_count": len(dump.get("zone_telemetry") or []),
        }

    async def async_press(self) -> None:
        await self.coordinator.async_trigger_function_dump()
