"""Switch platform for VISTA-20P chime mode and per-zone bypass controls."""

from __future__ import annotations

from typing import Any

from homeassistant.components.switch import SwitchEntity
from homeassistant.config_entries import ConfigEntry
from homeassistant.const import EntityCategory
from homeassistant.core import HomeAssistant
from homeassistant.exceptions import HomeAssistantError
from homeassistant.helpers.entity_platform import AddEntitiesCallback

from .const import CONF_DEFAULT_PIN, DOMAIN
from .coordinator import VistaEcpDataUpdateCoordinator
from .entity import VistaEcpEntity


def _entry_pin(entry: ConfigEntry) -> str:
    pin = str(entry.options.get(CONF_DEFAULT_PIN) or entry.data.get(CONF_DEFAULT_PIN) or "").strip()
    if len(pin) < 4:
        raise HomeAssistantError(
            "Configure Default PIN in VISTA ECP Bridge options or use the service with a code."
        )
    return pin


async def async_setup_entry(
    hass: HomeAssistant,
    entry: ConfigEntry,
    async_add_entities: AddEntitiesCallback,
) -> None:
    """Set up chime and per-zone bypass switches."""
    coordinator: VistaEcpDataUpdateCoordinator = hass.data[DOMAIN][entry.entry_id]

    entities: list[SwitchEntity] = [VistaChimeSwitch(coordinator, entry)]
    added_zones: set[int] = set()
    for z in (coordinator.data or {}).get("zones") or []:
        znum = int(z.get("zone", 0))
        if znum > 0 and znum not in added_zones:
            added_zones.add(znum)
            entities.append(VistaZoneBypassSwitch(coordinator, entry, znum))

    async_add_entities(entities)

    def _on_new_zones(zone_ids: list[int]) -> None:
        new_entities: list[SwitchEntity] = []
        for zid in zone_ids:
            if zid not in added_zones:
                added_zones.add(zid)
                new_entities.append(VistaZoneBypassSwitch(coordinator, entry, zid))
        if new_entities:
            async_add_entities(new_entities)

    entry.async_on_unload(coordinator.register_new_zones_callback(_on_new_zones))


class VistaChimeSwitch(VistaEcpEntity, SwitchEntity):
    """Switch to toggle VISTA-20P door chime ([PIN] + 9)."""

    _attr_name = "Chime"
    _attr_icon = "mdi:bell-ring-outline"

    def __init__(
        self, coordinator: VistaEcpDataUpdateCoordinator, entry: ConfigEntry
    ) -> None:
        super().__init__(coordinator, "chime_switch")
        self._entry = entry

    @property
    def is_on(self) -> bool:
        return bool(self.panel_data.get("chime", False))

    async def _toggle(self, desired: bool) -> None:
        if self.is_on == desired:
            return
        await self.coordinator.client.async_toggle_chime(_entry_pin(self._entry))
        await self.coordinator.async_request_refresh()

    async def async_turn_on(self, **kwargs: Any) -> None:
        await self._toggle(True)

    async def async_turn_off(self, **kwargs: Any) -> None:
        await self._toggle(False)


class VistaZoneBypassSwitch(VistaEcpEntity, SwitchEntity):
    """Switch to bypass/unbypass a VISTA-20P zone ([PIN] + 6 + [Zone])."""

    _attr_icon = "mdi:shield-off-outline"
    _attr_entity_category = EntityCategory.CONFIG

    def __init__(
        self,
        coordinator: VistaEcpDataUpdateCoordinator,
        entry: ConfigEntry,
        zone_number: int,
    ) -> None:
        super().__init__(coordinator, f"zone_{zone_number:02d}_bypass")
        self._entry = entry
        self._zone_number = zone_number
        self._attr_name = f"Zone {zone_number:02d} Bypass"

    def _zone_dict(self) -> dict[str, Any]:
        for z in (self.coordinator.data or {}).get("zones") or []:
            if int(z.get("zone", 0)) == self._zone_number:
                return z
        return {}

    @property
    def is_on(self) -> bool:
        return bool(self._zone_dict().get("bypass", False))

    async def _toggle(self, desired: bool) -> None:
        if self.is_on == desired:
            return
        await self.coordinator.client.async_bypass_zone(
            _entry_pin(self._entry), self._zone_number
        )
        await self.coordinator.async_request_refresh()

    async def async_turn_on(self, **kwargs: Any) -> None:
        await self._toggle(True)

    async def async_turn_off(self, **kwargs: Any) -> None:
        await self._toggle(False)
