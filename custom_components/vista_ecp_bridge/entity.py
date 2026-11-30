"""Shared base entity for VISTA-20P & ADT ECP Bridge."""

from __future__ import annotations

from typing import Any

from homeassistant.helpers.device_registry import DeviceInfo
from homeassistant.helpers.update_coordinator import CoordinatorEntity

from .const import DOMAIN
from .coordinator import VistaEcpDataUpdateCoordinator


class VistaEcpEntity(CoordinatorEntity[VistaEcpDataUpdateCoordinator]):
    """Base entity linked to the ESP32-C6 bridge device."""

    _attr_has_entity_name = True

    def __init__(
        self,
        coordinator: VistaEcpDataUpdateCoordinator,
        unique_suffix: str,
    ) -> None:
        super().__init__(coordinator)
        net = (coordinator.data or {}).get("network") or {}
        sta_mac = (net.get("sta_mac") or coordinator.client.host).lower()
        hostname = net.get("hostname") or "adthack"

        self._sta_mac = sta_mac
        self._attr_unique_id = f"{sta_mac}_{unique_suffix}"
        self._attr_device_info = DeviceInfo(
            identifiers={(DOMAIN, sta_mac)},
            name=f"VISTA-20P ECP Bridge ({hostname})",
            manufacturer="Honeywell / Espressif",
            model="SAVS20P5 WA3000-9.12 via ESP32-C6",
            sw_version="1.0.0-esp32c6",
            configuration_url=coordinator.client.base_url,
        )

    @property
    def panel_data(self) -> dict[str, Any]:
        return (self.coordinator.data or {}).get("panel") or {}

    @property
    def network_data(self) -> dict[str, Any]:
        return (self.coordinator.data or {}).get("network") or {}
