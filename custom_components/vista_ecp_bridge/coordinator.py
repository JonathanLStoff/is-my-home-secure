"""DataUpdateCoordinator for the VISTA-20P & ADT ECP Bridge."""

from __future__ import annotations

from datetime import timedelta
import logging
from typing import Any, Callable

from homeassistant.core import HomeAssistant
from homeassistant.exceptions import ConfigEntryAuthFailed
from homeassistant.helpers.update_coordinator import DataUpdateCoordinator, UpdateFailed

from .api import (
    VistaBridgeAuthError,
    VistaBridgeConnectionError,
    VistaEcpBridgeApiClient,
)
from .const import DEFAULT_SCAN_INTERVAL, DOMAIN, EVENT_FUNCTION_DUMP

_LOGGER = logging.getLogger(__name__)


class VistaEcpDataUpdateCoordinator(DataUpdateCoordinator[dict[str, Any]]):
    """Polls /api/status and coordinates commands and dynamic zone discovery."""

    def __init__(
        self,
        hass: HomeAssistant,
        client: VistaEcpBridgeApiClient,
        entry_id: str,
    ) -> None:
        super().__init__(
            hass,
            _LOGGER,
            name=f"{DOMAIN}_{client.host}",
            update_interval=timedelta(seconds=DEFAULT_SCAN_INTERVAL),
        )
        self.client = client
        self.entry_id = entry_id
        self.known_zones: set[int] = set()
        self.last_function_dump: dict[str, Any] | None = None
        self._new_zones_callbacks: list[Callable[[list[int]], None]] = []
        self._prev_alerts: dict[str, bool] = {}
        self._was_ecp_synced: bool = False

    def register_new_zones_callback(
        self, callback: Callable[[list[int]], None]
    ) -> Callable[[], None]:
        """Register listener invoked when newly seen ECP zones appear."""
        self._new_zones_callbacks.append(callback)

        def _remove() -> None:
            if callback in self._new_zones_callbacks:
                self._new_zones_callbacks.remove(callback)

        return _remove

    async def _async_update_data(self) -> dict[str, Any]:
        try:
            data = await self.client.async_get_status()
        except VistaBridgeAuthError as err:
            raise ConfigEntryAuthFailed(str(err)) from err
        except VistaBridgeConnectionError as err:
            raise UpdateFailed(f"Unable to poll VISTA ECP Bridge: {err}") from err

        zones = data.get("zones") or []
        newly_discovered: list[int] = []
        for z in zones:
            znum = int(z.get("zone", 0))
            if znum > 0 and znum not in self.known_zones:
                self.known_zones.add(znum)
                newly_discovered.append(znum)

        if newly_discovered:
            newly_discovered.sort()
            for cb in list(self._new_zones_callbacks):
                cb(newly_discovered)

        self._check_trouble_notifications(data.get("panel") or {})
        return data

    def _check_trouble_notifications(self, panel: dict[str, Any]) -> None:
        """Create or dismiss HA persistent notifications on trouble transitions."""
        synced = bool(panel.get("ecp_synced", False))
        if synced:
            self._was_ecp_synced = True
        line1 = str(panel.get("line1", "")).upper()
        conditions: dict[str, tuple[bool, str, str]] = {
            "low_battery": (
                bool(panel.get("low_battery", False)),
                "VISTA-20P Low Battery",
                "Panel reports SYSTEM LO BAT. Check or replace the 12V backup battery.",
            ),
            "ac_loss": (
                not bool(panel.get("ac_power", True)),
                "VISTA-20P AC Power Loss",
                "Panel reports AC power loss (running on backup battery).",
            ),
            "fault_100_rf": (
                "FAULT 100" in line1,
                "VISTA-20P RF Receiver Fault (100)",
                "Panel LCD reports FAULT 100 RF RECEIVER.",
            ),
            "ecp_desync": (
                self._was_ecp_synced and not synced,
                "VISTA-20P ECP Bus Desync",
                "ESP32-C6 bridge lost ECP bus sync. Check yellow/green ECP wiring.",
            ),
        }
        for key, (active, title, msg) in conditions.items():
            prev = self._prev_alerts.get(key)
            if active and prev is not True:
                self.hass.async_create_task(
                    self.hass.services.async_call(
                        "persistent_notification",
                        "create",
                        {
                            "notification_id": f"{DOMAIN}_{self.entry_id}_{key}",
                            "title": title,
                            "message": msg,
                        },
                    )
                )
            elif not active and prev is True:
                self.hass.async_create_task(
                    self.hass.services.async_call(
                        "persistent_notification",
                        "dismiss",
                        {"notification_id": f"{DOMAIN}_{self.entry_id}_{key}"},
                    )
                )
            self._prev_alerts[key] = active

    async def async_trigger_function_dump(self) -> dict[str, Any]:
        """Fetch function dump from ESP32-C6 and fire HA event."""
        dump = await self.client.async_get_function_dump()
        self.last_function_dump = dump
        self.hass.bus.async_fire(
            EVENT_FUNCTION_DUMP,
            {
                "entry_id": self.entry_id,
                "host": self.client.host,
                "sta_mac": dump.get("device_identity", {}).get("sta_mac", ""),
                "captured_installer_code": dump.get("passcode_management", {}).get(
                    "captured_installer_code", ""
                ),
                "report": dump,
            },
        )
        self.async_update_listeners()
        return dump
