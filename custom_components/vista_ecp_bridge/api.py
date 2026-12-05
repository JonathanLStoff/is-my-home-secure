"""Async HTTP REST client for the ESP32-C6 VISTA-20P ECP Bridge."""

from __future__ import annotations

import asyncio
import json
import urllib.error
import urllib.parse
import urllib.request
from typing import Any


class VistaBridgeError(Exception):
    """Base exception for VISTA ECP Bridge errors."""


class VistaBridgeConnectionError(VistaBridgeError):
    """Raised when the ESP32-C6 bridge cannot be reached."""


class VistaBridgeAuthError(VistaBridgeError):
    """Raised when the X-API-Password header is rejected (HTTP 401)."""


class VistaBridgeCommandError(VistaBridgeError):
    """Raised when a command payload is rejected by the bridge."""


class VistaEcpBridgeApiClient:
    """Direct HTTP client talking to http://<ip>:8080/api/* with X-API-Password."""

    def __init__(
        self,
        host: str,
        port: int = 8080,
        api_password: str = "",
        session: Any | None = None,
        timeout: float = 8.0,
    ) -> None:
        self._host = host.strip()
        self._port = int(port)
        self._api_password = api_password or ""
        self._session = session
        self._timeout = timeout

    @property
    def host(self) -> str:
        return self._host

    @property
    def port(self) -> int:
        return self._port

    @property
    def base_url(self) -> str:
        return f"http://{self._host}:{self._port}"

    def _headers(self, has_json_body: bool = False) -> dict[str, str]:
        headers: dict[str, str] = {"Accept": "application/json"}
        if self._api_password:
            headers["X-API-Password"] = self._api_password
        if has_json_body:
            headers["Content-Type"] = "application/json"
        return headers

    async def _request_json(
        self,
        method: str,
        path: str,
        payload: dict[str, Any] | None = None,
        query: dict[str, str] | None = None,
    ) -> dict[str, Any]:
        params = dict(query or {})
        params["auth"] = "1"
        qs = urllib.parse.urlencode(params)
        url = f"{self.base_url}{path}?{qs}"
        headers = self._headers(has_json_body=payload is not None)
        body_bytes = json.dumps(payload).encode("utf-8") if payload is not None else None

        if self._session is not None:
            return await self._request_via_aiohttp(method, url, headers, body_bytes)
        return await asyncio.to_thread(
            self._request_via_urllib, method, url, headers, body_bytes
        )

    async def _request_via_aiohttp(
        self,
        method: str,
        url: str,
        headers: dict[str, str],
        body_bytes: bytes | None,
    ) -> dict[str, Any]:
        import aiohttp

        try:
            timeout = aiohttp.ClientTimeout(total=self._timeout)
            async with self._session.request(
                method, url, headers=headers, data=body_bytes, timeout=timeout
            ) as resp:
                raw_text = await resp.text()
                if resp.status == 401:
                    raise VistaBridgeAuthError("Invalid API password")
                if resp.status >= 500:
                    raise VistaBridgeConnectionError(
                        f"Bridge HTTP {resp.status}: {raw_text}"
                    )
                try:
                    data = json.loads(raw_text)
                except json.JSONDecodeError as err:
                    raise VistaBridgeConnectionError(
                        f"Malformed JSON from bridge: {err}"
                    ) from err
                if resp.status >= 400:
                    raise VistaBridgeCommandError(
                        data.get("error") or data.get("message") or f"HTTP {resp.status}"
                    )
                return data
        except (VistaBridgeAuthError, VistaBridgeCommandError):
            raise
        except Exception as err:
            if isinstance(err, VistaBridgeConnectionError):
                raise
            raise VistaBridgeConnectionError(
                f"Error communicating with {url}: {err}"
            ) from err

    def _request_via_urllib(
        self,
        method: str,
        url: str,
        headers: dict[str, str],
        body_bytes: bytes | None,
    ) -> dict[str, Any]:
        req = urllib.request.Request(
            url, data=body_bytes, headers=headers, method=method
        )
        try:
            with urllib.request.urlopen(req, timeout=self._timeout) as resp:
                raw_text = resp.read().decode("utf-8")
                status = resp.status
        except urllib.error.HTTPError as err:
            raw_text = err.read().decode("utf-8", errors="replace")
            if err.code == 401:
                raise VistaBridgeAuthError("Invalid API password") from err
            if err.code >= 500:
                raise VistaBridgeConnectionError(
                    f"Bridge HTTP {err.code}: {raw_text}"
                ) from err
            try:
                err_json = json.loads(raw_text)
            except json.JSONDecodeError:
                err_json = {}
            raise VistaBridgeCommandError(
                err_json.get("error")
                or err_json.get("message")
                or f"HTTP {err.code}"
            ) from err
        except (urllib.error.URLError, TimeoutError, OSError) as err:
            raise VistaBridgeConnectionError(
                f"Unable to reach {url}: {err}"
            ) from err

        try:
            data = json.loads(raw_text)
        except json.JSONDecodeError as err:
            raise VistaBridgeConnectionError(
                f"Malformed JSON from {url}: {err}"
            ) from err

        if status >= 400:
            raise VistaBridgeCommandError(f"HTTP {status}")
        return data

    async def async_get_status(self) -> dict[str, Any]:
        """Fetch full panel, network, zone, and MQTT status from /api/status."""
        return await self._request_json("GET", "/api/status")

    async def async_send_command(
        self,
        action: str,
        code: str = "",
        keys: str = "",
        zone: int | None = None,
        slot: int | None = None,
        installer_code: str = "",
        new_code: str = "",
    ) -> dict[str, Any]:
        """Execute an arm/disarm/keypad/programming action via POST /api/command."""
        payload: dict[str, Any] = {"action": action}
        if code:
            payload["code"] = code
        if keys:
            payload["keys"] = keys
        if zone is not None:
            payload["zone"] = int(zone)
        if slot is not None:
            payload["slot"] = int(slot)
        if installer_code:
            payload["installer_code"] = installer_code
        if new_code:
            payload["new_code"] = new_code
        return await self._request_json("POST", "/api/command", payload=payload)

    async def async_arm_away(self, code: str = "") -> dict[str, Any]:
        return await self.async_send_command("arm_away", code=code)

    async def async_arm_home(self, code: str = "") -> dict[str, Any]:
        return await self.async_send_command("arm_home", code=code)

    async def async_arm_night(self, code: str = "") -> dict[str, Any]:
        return await self.async_send_command("arm_night", code=code)

    async def async_arm_instant(self, code: str = "") -> dict[str, Any]:
        return await self.async_send_command("arm_instant", code=code)

    async def async_arm_max(self, code: str = "") -> dict[str, Any]:
        return await self.async_send_command("arm_max", code=code)

    async def async_disarm(self, code: str) -> dict[str, Any]:
        return await self.async_send_command("disarm", code=code)

    async def async_toggle_chime(self, code: str) -> dict[str, Any]:
        return await self.async_send_command("toggle_chime", code=code)

    async def async_bypass_zone(self, code: str, zone: int) -> dict[str, Any]:
        return await self.async_send_command("bypass_zone", code=code, zone=zone)

    async def async_read_installer_code(self) -> dict[str, Any]:
        return await self.async_send_command("read_installer_code")

    async def async_exit_programming(self) -> dict[str, Any]:
        return await self.async_send_command("exit_programming")

    async def async_set_user_code(
        self, master_code: str, slot: int, new_code: str
    ) -> dict[str, Any]:
        return await self.async_send_command(
            "set_user_code", code=master_code, slot=slot, new_code=new_code
        )

    async def async_delete_user_code(
        self, master_code: str, slot: int
    ) -> dict[str, Any]:
        return await self.async_send_command(
            "delete_user_code", code=master_code, slot=slot
        )

    async def async_disable_dialer(self) -> dict[str, Any]:
        return await self.async_send_command("disable_dialer")

    async def async_send_keys(self, keys: str) -> dict[str, Any]:
        return await self.async_send_command("keypad", keys=keys)

    async def async_reboot_panel(
        self, installer_entry: bool = False, duration_ms: int | None = None
    ) -> dict[str, Any]:
        """Trigger the panel power-cycle relay via POST /api/reboot."""
        payload: dict[str, Any] = {"installer_entry": bool(installer_entry)}
        if duration_ms is not None:
            payload["duration_ms"] = int(duration_ms)
        return await self._request_json("POST", "/api/reboot", payload=payload)

    async def async_get_function_dump(self) -> dict[str, Any]:
        """Download full structured JSON capability report from /api/function-dump."""
        return await self._request_json(
            "GET", "/api/function-dump", query={"format": "json"}
        )

    async def async_get_config_backup(self) -> dict[str, Any]:
        """Download CRC32-verified configuration backup from /api/config/backup."""
        return await self._request_json("GET", "/api/config/backup")
