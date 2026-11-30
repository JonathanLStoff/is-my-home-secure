"""Binary Sensor platform for VISTA-20P zones and system health."""

from __future__ import annotations

from typing import Any

from homeassistant.components.binary_sensor import (
    BinarySensorDeviceClass,
    BinarySensorEntity,
)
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
    """Set up zone and system diagnostic binary sensors."""
    coordinator: VistaEcpDataUpdateCoordinator = hass.data[DOMAIN][entry.entry_id]

    entities: list[BinarySensorEntity] = [
        VistaSystemBinarySensor(
            coordinator,
            key="ac_power",
            name="AC Power",
            device_class=BinarySensorDeviceClass.PLUG,
            entity_category=EntityCategory.DIAGNOSTIC,
        ),
        VistaSystemBinarySensor(
            coordinator,
            key="low_battery",
            name="Low Battery",
            device_class=BinarySensorDeviceClass.BATTERY,
            entity_category=EntityCategory.DIAGNOSTIC,
        ),
        VistaSystemBinarySensor(
            coordinator,
            key="trouble",
            name="System Trouble",
            device_class=BinarySensorDeviceClass.PROBLEM,
            entity_category=EntityCategory.DIAGNOSTIC,
        ),
        VistaSystemBinarySensor(
            coordinator,
            key="ecp_synced",
            name="ECP Bus Sync",
            device_class=BinarySensorDeviceClass.CONNECTIVITY,
            entity_category=EntityCategory.DIAGNOSTIC,
        ),
    ]

    added_zones: set[int] = set()
    for z in (coordinator.data or {}).get("zones") or []:
        znum = int(z.get("zone", 0))
        if znum > 0 and znum not in added_zones:
            added_zones.add(znum)
            entities.append(VistaZoneBinarySensor(coordinator, znum))

    async_add_entities(entities)

    def _on_new_zones(zone_ids: list[int]) -> None:
        new_entities: list[BinarySensorEntity] = []
        for zid in zone_ids:
            if zid not in added_zones:
                added_zones.add(zid)
                new_entities.append(VistaZoneBinarySensor(coordinator, zid))
        if new_entities:
            async_add_entities(new_entities)

    entry.async_on_unload(coordinator.register_new_zones_callback(_on_new_zones))


class VistaZoneBinarySensor(VistaEcpEntity, BinarySensorEntity):
    """Real-time open/closed state of a wired or wireless VISTA-20P zone."""

    _attr_device_class = BinarySensorDeviceClass.OPENING

    def __init__(
        self, coordinator: VistaEcpDataUpdateCoordinator, zone_number: int
    ) -> None:
        super().__init__(coordinator, f"zone_{zone_number:02d}")
        self._zone_number = zone_number
        self._attr_name = f"Zone {zone_number:02d}"

    def _zone_dict(self) -> dict[str, Any]:
        for z in (self.coordinator.data or {}).get("zones") or []:
            if int(z.get("zone", 0)) == self._zone_number:
                return z
        return {}

    @property
    def is_on(self) -> bool:
        return bool(self._zone_dict().get("open", False))

    @property
    def extra_state_attributes(self) -> dict[str, Any]:
        z = self._zone_dict()
        return {
            "zone": self._zone_number,
            "wiring_type": "hardwired" if self._zone_number <= 8 else "expander_or_rf",
            "bypass": z.get("bypass", False),
            "check": z.get("check", False),
            "alarm": z.get("alarm", False),
            "fault_count": z.get("fault_count", 0),
            "updated_ms": z.get("updated_ms", 0),
        }


class VistaSystemBinarySensor(VistaEcpEntity, BinarySensorEntity):
    """System-level trouble, power, and ECP bus sync binary sensor."""

    def __init__(
        self,
        coordinator: VistaEcpDataUpdateCoordinator,
        key: str,
        name: str,
        device_class: BinarySensorDeviceClass,
        entity_category: EntityCategory | None = None,
    ) -> None:
        super().__init__(coordinator, f"sys_{key}")
        self._key = key
        self._attr_name = name
        self._attr_device_class = device_class
        if entity_category is not None:
            self._attr_entity_category = entity_category

    @property
    def is_on(self) -> bool:
        return bool(self.panel_data.get(self._key, False))
