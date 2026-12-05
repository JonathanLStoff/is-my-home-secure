"""Config flow for VISTA-20P & ADT ECP Bridge (IP/mDNS + API password)."""

from __future__ import annotations

import logging
from typing import Any

import voluptuous as vol

from homeassistant import config_entries
from homeassistant.const import CONF_HOST, CONF_PORT
from homeassistant.data_entry_flow import FlowResult
from homeassistant.helpers.aiohttp_client import async_get_clientsession

from .api import (
    VistaBridgeAuthError,
    VistaBridgeConnectionError,
    VistaEcpBridgeApiClient,
)
from .const import (
    CONF_API_PASSWORD,
    CONF_DEFAULT_PIN,
    DEFAULT_API_PASSWORD,
    DEFAULT_HOST,
    DEFAULT_PORT,
    DOMAIN,
)

_LOGGER = logging.getLogger(__name__)


def _normalize_mac(mac: str) -> str:
    return mac.strip().lower().replace("-", ":")


class VistaEcpBridgeConfigFlow(config_entries.ConfigFlow, domain=DOMAIN):
    """Handle a config flow for VISTA-20P & ADT ECP Bridge."""

    VERSION = 1

    @staticmethod
    def async_get_options_flow(
        config_entry: config_entries.ConfigEntry,
    ) -> config_entries.OptionsFlow:
        return VistaEcpOptionsFlow(config_entry)

    def __init__(self) -> None:
        super().__init__()
        self._discovered_host: str = DEFAULT_HOST
        self._discovered_port: int = DEFAULT_PORT
        self._discovered_hostname: str = "adthack"
        self._discovered_mac: str = ""

    async def _async_validate_connection(
        self, host: str, port: int, api_password: str
    ) -> dict[str, Any]:
        session = async_get_clientsession(self.hass)
        client = VistaEcpBridgeApiClient(
            host=host,
            port=port,
            api_password=api_password,
            session=session,
        )
        return await client.async_get_status()

    async def async_step_user(
        self, user_input: dict[str, Any] | None = None
    ) -> FlowResult:
        """Handle manual IP / hostname + API password entry."""
        errors: dict[str, str] = {}

        if user_input is not None:
            host = user_input[CONF_HOST].strip()
            port = int(user_input.get(CONF_PORT, DEFAULT_PORT))
            api_password = user_input.get(CONF_API_PASSWORD, "")

            try:
                status = await self._async_validate_connection(
                    host, port, api_password
                )
            except VistaBridgeAuthError:
                errors["base"] = "invalid_auth"
            except VistaBridgeConnectionError:
                errors["base"] = "cannot_connect"
            except Exception:  # pragma: no cover - defensive guard
                _LOGGER.exception("Unexpected error validating VISTA ECP Bridge")
                errors["base"] = "unknown"
            else:
                net = status.get("network") or {}
                sta_mac = _normalize_mac(net.get("sta_mac") or host)
                hostname = net.get("hostname") or "adthack"

                await self.async_set_unique_id(sta_mac)
                self._abort_if_unique_id_configured(
                    updates={
                        CONF_HOST: host,
                        CONF_PORT: port,
                        CONF_API_PASSWORD: api_password,
                    }
                )

                return self.async_create_entry(
                    title=f"VISTA ECP Bridge ({hostname})",
                    data={
                        CONF_HOST: host,
                        CONF_PORT: port,
                        CONF_API_PASSWORD: api_password,
                    },
                )

        schema = vol.Schema(
            {
                vol.Required(CONF_HOST, default=DEFAULT_HOST): str,
                vol.Required(CONF_PORT, default=DEFAULT_PORT): int,
                vol.Optional(CONF_API_PASSWORD, default=DEFAULT_API_PASSWORD): str,
            }
        )
        return self.async_show_form(
            step_id="user", data_schema=schema, errors=errors
        )

    async def async_step_zeroconf(self, discovery_info: Any) -> FlowResult:
        """Handle mDNS / Zeroconf auto-discovery (_adthack._tcp.local.)."""
        host = str(getattr(discovery_info, "host", "") or DEFAULT_HOST)
        port = int(getattr(discovery_info, "port", DEFAULT_PORT) or DEFAULT_PORT)
        props = getattr(discovery_info, "properties", {}) or {}
        mac = _normalize_mac(str(props.get("mac", "")))
        hostname = str(props.get("hostname", "adthack"))

        self._discovered_host = host
        self._discovered_port = port
        self._discovered_hostname = hostname
        self._discovered_mac = mac

        if mac:
            await self.async_set_unique_id(mac)
            self._abort_if_unique_id_configured(
                updates={CONF_HOST: host, CONF_PORT: port}
            )

        self.context["title_placeholders"] = {
            "name": hostname,
            "host": host,
        }
        return await self.async_step_zeroconf_confirm()

    async def async_step_zeroconf_confirm(
        self, user_input: dict[str, Any] | None = None
    ) -> FlowResult:
        """Confirm discovered bridge and verify API password."""
        errors: dict[str, str] = {}

        if user_input is not None:
            api_password = user_input.get(CONF_API_PASSWORD, "")
            try:
                status = await self._async_validate_connection(
                    self._discovered_host, self._discovered_port, api_password
                )
            except VistaBridgeAuthError:
                errors["base"] = "invalid_auth"
            except VistaBridgeConnectionError:
                errors["base"] = "cannot_connect"
            else:
                net = status.get("network") or {}
                sta_mac = _normalize_mac(
                    net.get("sta_mac") or self._discovered_mac or self._discovered_host
                )
                hostname = net.get("hostname") or self._discovered_hostname
                await self.async_set_unique_id(sta_mac)
                self._abort_if_unique_id_configured(
                    updates={
                        CONF_HOST: self._discovered_host,
                        CONF_PORT: self._discovered_port,
                        CONF_API_PASSWORD: api_password,
                    }
                )
                return self.async_create_entry(
                    title=f"VISTA ECP Bridge ({hostname})",
                    data={
                        CONF_HOST: self._discovered_host,
                        CONF_PORT: self._discovered_port,
                        CONF_API_PASSWORD: api_password,
                    },
                )

        schema = vol.Schema(
            {
                vol.Optional(CONF_API_PASSWORD, default=DEFAULT_API_PASSWORD): str,
            }
        )
        return self.async_show_form(
            step_id="zeroconf_confirm",
            data_schema=schema,
            description_placeholders={
                "host": self._discovered_host,
                "port": str(self._discovered_port),
                "hostname": self._discovered_hostname,
            },
            errors=errors,
        )


class VistaEcpOptionsFlow(config_entries.OptionsFlow):
    """Options flow for default PIN used by Chime and Zone Bypass switches."""

    def __init__(self, config_entry: config_entries.ConfigEntry) -> None:
        self._config_entry = config_entry

    async def async_step_init(
        self, user_input: dict[str, Any] | None = None
    ) -> FlowResult:
        if user_input is not None:
            return self.async_create_entry(title="", data=user_input)
        current_pin = str(
            self._config_entry.options.get(CONF_DEFAULT_PIN)
            or self._config_entry.data.get(CONF_DEFAULT_PIN)
            or ""
        )
        return self.async_show_form(
            step_id="init",
            data_schema=vol.Schema(
                {vol.Optional(CONF_DEFAULT_PIN, default=current_pin): str}
            ),
        )
