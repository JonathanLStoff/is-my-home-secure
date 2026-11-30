"""The VISTA-20P & ADT ECP Bridge Home Assistant custom integration."""

from __future__ import annotations

from typing import Any

import voluptuous as vol

from homeassistant.config_entries import ConfigEntry
from homeassistant.const import CONF_HOST, CONF_PORT
from homeassistant.core import HomeAssistant, ServiceCall
from homeassistant.helpers.aiohttp_client import async_get_clientsession

from .api import VistaEcpBridgeApiClient
from .const import (
    CONF_API_PASSWORD,
    DEFAULT_PORT,
    DOMAIN,
    PLATFORMS,
    SERVICE_DUMP_FUNCTIONS,
    SERVICE_REBOOT_PANEL,
    SERVICE_SEND_KEYS,
)
from .coordinator import VistaEcpDataUpdateCoordinator


async def async_setup_entry(hass: HomeAssistant, entry: ConfigEntry) -> bool:
    """Set up VISTA-20P & ADT ECP Bridge from a config entry."""
    hass.data.setdefault(DOMAIN, {})

    session = async_get_clientsession(hass)
    client = VistaEcpBridgeApiClient(
        host=entry.data[CONF_HOST],
        port=entry.data.get(CONF_PORT, DEFAULT_PORT),
        api_password=entry.data.get(CONF_API_PASSWORD, ""),
        session=session,
    )

    coordinator = VistaEcpDataUpdateCoordinator(hass, client, entry.entry_id)
    await coordinator.async_config_entry_first_refresh()

    hass.data[DOMAIN][entry.entry_id] = coordinator
    await hass.config_entries.async_forward_entry_setups(entry, PLATFORMS)

    _async_register_services(hass)
    return True


def _async_register_services(hass: HomeAssistant) -> None:
    if hass.services.has_service(DOMAIN, SERVICE_SEND_KEYS):
        return

    def _iter_coordinators(call: ServiceCall) -> list[VistaEcpDataUpdateCoordinator]:
        target_id = call.data.get("entry_id")
        all_coords: dict[str, VistaEcpDataUpdateCoordinator] = hass.data.get(DOMAIN, {})
        if target_id and target_id in all_coords:
            return [all_coords[target_id]]
        return list(all_coords.values())

    async def _handle_send_keys(call: ServiceCall) -> None:
        keys = str(call.data["keys"])
        for coord in _iter_coordinators(call):
            await coord.client.async_send_keys(keys)
            await coord.async_request_refresh()

    async def _handle_reboot_panel(call: ServiceCall) -> None:
        installer_entry = bool(call.data.get("installer_entry", False))
        duration_ms = call.data.get("duration_ms")
        for coord in _iter_coordinators(call):
            await coord.client.async_reboot_panel(
                installer_entry=installer_entry, duration_ms=duration_ms
            )
            await coord.async_request_refresh()

    async def _handle_dump_functions(call: ServiceCall) -> None:
        for coord in _iter_coordinators(call):
            await coord.async_trigger_function_dump()

    hass.services.async_register(
        DOMAIN,
        SERVICE_SEND_KEYS,
        _handle_send_keys,
        schema=vol.Schema(
            {
                vol.Required("keys"): str,
                vol.Optional("entry_id"): str,
            }
        ),
    )
    hass.services.async_register(
        DOMAIN,
        SERVICE_REBOOT_PANEL,
        _handle_reboot_panel,
        schema=vol.Schema(
            {
                vol.Optional("installer_entry", default=False): bool,
                vol.Optional("duration_ms"): int,
                vol.Optional("entry_id"): str,
            }
        ),
    )
    hass.services.async_register(
        DOMAIN,
        SERVICE_DUMP_FUNCTIONS,
        _handle_dump_functions,
        schema=vol.Schema({vol.Optional("entry_id"): str}),
    )


async def async_unload_entry(hass: HomeAssistant, entry: ConfigEntry) -> bool:
    """Unload a config entry."""
    unload_ok = await hass.config_entries.async_unload_platforms(entry, PLATFORMS)
    if unload_ok:
        hass.data[DOMAIN].pop(entry.entry_id, None)
    return unload_ok
