"""The VISTA-20P & ADT ECP Bridge Home Assistant custom integration."""

from __future__ import annotations

import asyncio
from typing import Any

import voluptuous as vol

from homeassistant.config_entries import ConfigEntry
from homeassistant.const import CONF_HOST, CONF_PORT
from homeassistant.core import HomeAssistant, ServiceCall
from homeassistant.exceptions import HomeAssistantError
from homeassistant.helpers.aiohttp_client import async_get_clientsession

from .api import VistaEcpBridgeApiClient
from .const import (
    CONF_API_PASSWORD,
    DEFAULT_PORT,
    DOMAIN,
    PLATFORMS,
    SERVICE_BYPASS_ZONE,
    SERVICE_CAPTURE_INSTALLER_CODE,
    SERVICE_DELETE_USER_CODE,
    SERVICE_DISABLE_DIALER,
    SERVICE_DUMP_FUNCTIONS,
    SERVICE_REBOOT_PANEL,
    SERVICE_SEND_KEYS,
    SERVICE_SET_USER_CODE,
    SERVICE_TOGGLE_CHIME,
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

    async def _handle_bypass_zone(call: ServiceCall) -> None:
        code = str(call.data["code"])
        zone = int(call.data["zone"])
        for coord in _iter_coordinators(call):
            await coord.client.async_bypass_zone(code, zone)
            await coord.async_request_refresh()

    async def _handle_toggle_chime(call: ServiceCall) -> None:
        code = str(call.data["code"])
        for coord in _iter_coordinators(call):
            await coord.client.async_toggle_chime(code)
            await coord.async_request_refresh()

    async def _handle_capture_installer_code(call: ServiceCall) -> None:
        exit_after = bool(call.data.get("exit_after", True))
        for coord in _iter_coordinators(call):
            await coord.client.async_read_installer_code()
            await asyncio.sleep(4.0)
            if exit_after:
                await coord.client.async_exit_programming()
            await coord.async_request_refresh()

    async def _handle_set_user_code(call: ServiceCall) -> None:
        master_code = str(call.data["master_code"])
        slot = int(call.data["slot"])
        new_code = str(call.data["new_code"])
        for coord in _iter_coordinators(call):
            await coord.client.async_set_user_code(master_code, slot, new_code)
            await coord.async_request_refresh()

    async def _handle_delete_user_code(call: ServiceCall) -> None:
        master_code = str(call.data["master_code"])
        slot = int(call.data["slot"])
        for coord in _iter_coordinators(call):
            await coord.client.async_delete_user_code(master_code, slot)
            await coord.async_request_refresh()

    async def _handle_disable_dialer(call: ServiceCall) -> None:
        force = bool(call.data.get("force", False))
        exit_after = bool(call.data.get("exit_after", True))
        for coord in _iter_coordinators(call):
            panel = (coord.data or {}).get("panel") or {}
            if not force and not panel.get("in_programming", False):
                raise HomeAssistantError(
                    "Panel is not in programming mode; pass force=true or enter *+# first."
                )
            await coord.client.async_disable_dialer()
            if exit_after:
                await coord.client.async_exit_programming()
            await coord.async_request_refresh()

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
    hass.services.async_register(
        DOMAIN,
        SERVICE_BYPASS_ZONE,
        _handle_bypass_zone,
        schema=vol.Schema(
            {
                vol.Required("code"): str,
                vol.Required("zone"): vol.All(int, vol.Range(min=1, max=64)),
                vol.Optional("entry_id"): str,
            }
        ),
    )
    hass.services.async_register(
        DOMAIN,
        SERVICE_TOGGLE_CHIME,
        _handle_toggle_chime,
        schema=vol.Schema(
            {
                vol.Required("code"): str,
                vol.Optional("entry_id"): str,
            }
        ),
    )
    hass.services.async_register(
        DOMAIN,
        SERVICE_CAPTURE_INSTALLER_CODE,
        _handle_capture_installer_code,
        schema=vol.Schema(
            {
                vol.Optional("exit_after", default=True): bool,
                vol.Optional("entry_id"): str,
            }
        ),
    )
    hass.services.async_register(
        DOMAIN,
        SERVICE_SET_USER_CODE,
        _handle_set_user_code,
        schema=vol.Schema(
            {
                vol.Required("master_code"): str,
                vol.Required("slot"): vol.All(int, vol.Range(min=3, max=33)),
                vol.Required("new_code"): str,
                vol.Optional("entry_id"): str,
            }
        ),
    )
    hass.services.async_register(
        DOMAIN,
        SERVICE_DELETE_USER_CODE,
        _handle_delete_user_code,
        schema=vol.Schema(
            {
                vol.Required("master_code"): str,
                vol.Required("slot"): vol.All(int, vol.Range(min=3, max=33)),
                vol.Optional("entry_id"): str,
            }
        ),
    )
    hass.services.async_register(
        DOMAIN,
        SERVICE_DISABLE_DIALER,
        _handle_disable_dialer,
        schema=vol.Schema(
            {
                vol.Optional("force", default=False): bool,
                vol.Optional("exit_after", default=True): bool,
                vol.Optional("entry_id"): str,
            }
        ),
    )


async def async_unload_entry(hass: HomeAssistant, entry: ConfigEntry) -> bool:
    """Unload a config entry."""
    unload_ok = await hass.config_entries.async_unload_platforms(entry, PLATFORMS)
    if unload_ok:
        hass.data[DOMAIN].pop(entry.entry_id, None)
    return unload_ok
