"""End-to-end unit tests for custom_components/vista_ecp_bridge."""

from __future__ import annotations

import asyncio
from enum import Enum, IntFlag


class StrEnum(str, Enum):
    def __str__(self) -> str:
        return str(self.value)
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
import sys
import threading
import types
from typing import Any
import unittest


def _install_ha_stubs_if_missing() -> None:
    """Provide lightweight Home Assistant module shims when running outside HA Core."""
    try:
        import homeassistant  # noqa: F401
        return
    except ImportError:
        pass

    # Minimal voluptuous stub if not installed in bare Python env
    if "voluptuous" not in sys.modules:
        vol = types.ModuleType("voluptuous")

        class _Marker:
            def __init__(self, key: str, default: Any = None) -> None:
                self.key = key
                self.default = default

        class Schema:
            def __init__(self, schema: Any) -> None:
                self.schema = schema

            def __call__(self, data: Any) -> Any:
                return data

        vol.Required = _Marker  # type: ignore[attr-defined]
        vol.Optional = _Marker  # type: ignore[attr-defined]
        vol.Schema = Schema  # type: ignore[attr-defined]
        sys.modules["voluptuous"] = vol

    ha = types.ModuleType("homeassistant")
    sys.modules["homeassistant"] = ha

    # homeassistant.const
    ha_const = types.ModuleType("homeassistant.const")
    ha_const.CONF_HOST = "host"  # type: ignore[attr-defined]
    ha_const.CONF_PORT = "port"  # type: ignore[attr-defined]

    class EntityCategory(StrEnum):
        CONFIG = "config"
        DIAGNOSTIC = "diagnostic"

    ha_const.EntityCategory = EntityCategory  # type: ignore[attr-defined]
    sys.modules["homeassistant.const"] = ha_const
    ha.const = ha_const  # type: ignore[attr-defined]

    # homeassistant.exceptions
    ha_exc = types.ModuleType("homeassistant.exceptions")

    class ConfigEntryAuthFailed(Exception):
        pass

    ha_exc.ConfigEntryAuthFailed = ConfigEntryAuthFailed  # type: ignore[attr-defined]
    sys.modules["homeassistant.exceptions"] = ha_exc

    # homeassistant.core
    ha_core = types.ModuleType("homeassistant.core")

    class EventBus:
        def __init__(self) -> None:
            self.events: list[tuple[str, dict[str, Any]]] = []

        def async_fire(self, event_type: str, event_data: dict[str, Any]) -> None:
            self.events.append((event_type, event_data))

    class ServiceRegistry:
        def __init__(self) -> None:
            self._services: dict[tuple[str, str], Any] = {}

        def has_service(self, domain: str, service: str) -> bool:
            return (domain, service) in self._services

        def async_register(
            self, domain: str, service: str, handler: Any, schema: Any = None
        ) -> None:
            self._services[(domain, service)] = handler

    class ConfigEntriesManager:
        def __init__(self) -> None:
            self.forwarded: list[tuple[Any, list[str]]] = []

        async def async_forward_entry_setups(
            self, entry: Any, platforms: list[str]
        ) -> None:
            self.forwarded.append((entry, list(platforms)))

        async def async_unload_platforms(
            self, entry: Any, platforms: list[str]
        ) -> bool:
            return True

    class HomeAssistant:
        def __init__(self) -> None:
            self.data: dict[str, Any] = {}
            self.bus = EventBus()
            self.services = ServiceRegistry()
            self.config_entries = ConfigEntriesManager()

    class ServiceCall:
        def __init__(self, data: dict[str, Any]) -> None:
            self.data = data

    ha_core.HomeAssistant = HomeAssistant  # type: ignore[attr-defined]
    ha_core.ServiceCall = ServiceCall  # type: ignore[attr-defined]
    sys.modules["homeassistant.core"] = ha_core

    # homeassistant.config_entries & data_entry_flow
    ha_flow = types.ModuleType("homeassistant.data_entry_flow")
    ha_flow.FlowResult = dict  # type: ignore[attr-defined]
    sys.modules["homeassistant.data_entry_flow"] = ha_flow

    ha_ce = types.ModuleType("homeassistant.config_entries")

    class AbortFlow(Exception):
        def __init__(self, reason: str) -> None:
            self.reason = reason

    class ConfigEntry:
        def __init__(self, entry_id: str, data: dict[str, Any]) -> None:
            self.entry_id = entry_id
            self.data = data
            self._unloads: list[Any] = []

        def async_on_unload(self, fn: Any) -> None:
            self._unloads.append(fn)

    class ConfigFlow:
        def __init_subclass__(cls, domain: str | None = None, **kwargs: Any) -> None:
            super().__init_subclass__(**kwargs)
            cls._domain = domain

        def __init__(self) -> None:
            self.hass: Any = None
            self.context: dict[str, Any] = {}
            self.unique_id: str | None = None
            self._existing_ids: set[str] = set()

        async def async_set_unique_id(self, uid: str) -> None:
            self.unique_id = uid

        def _abort_if_unique_id_configured(
            self, updates: dict[str, Any] | None = None
        ) -> None:
            if self.unique_id and self.unique_id in self._existing_ids:
                raise AbortFlow("already_configured")

        def async_create_entry(
            self, title: str, data: dict[str, Any]
        ) -> dict[str, Any]:
            return {"type": "create_entry", "title": title, "data": data}

        def async_show_form(
            self,
            step_id: str,
            data_schema: Any = None,
            errors: dict[str, str] | None = None,
            description_placeholders: dict[str, str] | None = None,
        ) -> dict[str, Any]:
            return {
                "type": "form",
                "step_id": step_id,
                "errors": errors or {},
            }

    ha_ce.ConfigEntry = ConfigEntry  # type: ignore[attr-defined]
    ha_ce.ConfigFlow = ConfigFlow  # type: ignore[attr-defined]
    ha_ce.AbortFlow = AbortFlow  # type: ignore[attr-defined]
    sys.modules["homeassistant.config_entries"] = ha_ce
    ha.config_entries = ha_ce  # type: ignore[attr-defined]

    # homeassistant.helpers.*
    ha_helpers = types.ModuleType("homeassistant.helpers")
    sys.modules["homeassistant.helpers"] = ha_helpers

    ha_aio = types.ModuleType("homeassistant.helpers.aiohttp_client")
    ha_aio.async_get_clientsession = lambda hass: None  # type: ignore[attr-defined]
    sys.modules["homeassistant.helpers.aiohttp_client"] = ha_aio

    ha_dr = types.ModuleType("homeassistant.helpers.device_registry")
    ha_dr.DeviceInfo = dict  # type: ignore[attr-defined]
    sys.modules["homeassistant.helpers.device_registry"] = ha_dr

    ha_ep = types.ModuleType("homeassistant.helpers.entity_platform")
    ha_ep.AddEntitiesCallback = Any  # type: ignore[attr-defined]
    sys.modules["homeassistant.helpers.entity_platform"] = ha_ep

    ha_uc = types.ModuleType("homeassistant.helpers.update_coordinator")

    class UpdateFailed(Exception):
        pass

    class DataUpdateCoordinator:
        def __class_getitem__(cls, item: Any) -> Any:
            return cls

        def __init__(
            self, hass: Any, logger: Any, name: str, update_interval: Any = None
        ) -> None:
            self.hass = hass
            self.name = name
            self.update_interval = update_interval
            self.data: Any = None
            self._listeners: list[Any] = []

        async def async_config_entry_first_refresh(self) -> None:
            self.data = await self._async_update_data()

        async def async_request_refresh(self) -> None:
            self.data = await self._async_update_data()
            self.async_update_listeners()

        def async_update_listeners(self) -> None:
            for cb in list(self._listeners):
                cb()

    class CoordinatorEntity:
        def __class_getitem__(cls, item: Any) -> Any:
            return cls

        def __init__(self, coordinator: Any) -> None:
            self.coordinator = coordinator

    ha_uc.UpdateFailed = UpdateFailed  # type: ignore[attr-defined]
    ha_uc.DataUpdateCoordinator = DataUpdateCoordinator  # type: ignore[attr-defined]
    ha_uc.CoordinatorEntity = CoordinatorEntity  # type: ignore[attr-defined]
    sys.modules["homeassistant.helpers.update_coordinator"] = ha_uc

    # Entity component modules
    ha_comp = types.ModuleType("homeassistant.components")
    sys.modules["homeassistant.components"] = ha_comp

    ha_acp = types.ModuleType("homeassistant.components.alarm_control_panel")

    class AlarmControlPanelState(StrEnum):
        DISARMED = "disarmed"
        ARMED_HOME = "armed_home"
        ARMED_AWAY = "armed_away"
        ARMED_NIGHT = "armed_night"
        TRIGGERED = "triggered"

    class AlarmControlPanelEntityFeature(IntFlag):
        ARM_HOME = 1
        ARM_AWAY = 2
        ARM_NIGHT = 4

    class CodeFormat(StrEnum):
        NUMBER = "number"

    class AlarmControlPanelEntity:
        pass

    ha_acp.AlarmControlPanelState = AlarmControlPanelState  # type: ignore[attr-defined]
    ha_acp.AlarmControlPanelEntityFeature = AlarmControlPanelEntityFeature  # type: ignore[attr-defined]
    ha_acp.CodeFormat = CodeFormat  # type: ignore[attr-defined]
    ha_acp.AlarmControlPanelEntity = AlarmControlPanelEntity  # type: ignore[attr-defined]
    sys.modules["homeassistant.components.alarm_control_panel"] = ha_acp

    ha_bs = types.ModuleType("homeassistant.components.binary_sensor")

    class BinarySensorDeviceClass(StrEnum):
        OPENING = "opening"
        PLUG = "plug"
        BATTERY = "battery"
        PROBLEM = "problem"
        CONNECTIVITY = "connectivity"

    class BinarySensorEntity:
        pass

    ha_bs.BinarySensorDeviceClass = BinarySensorDeviceClass  # type: ignore[attr-defined]
    ha_bs.BinarySensorEntity = BinarySensorEntity  # type: ignore[attr-defined]
    sys.modules["homeassistant.components.binary_sensor"] = ha_bs

    ha_sensor = types.ModuleType("homeassistant.components.sensor")

    class SensorEntity:
        pass

    ha_sensor.SensorEntity = SensorEntity  # type: ignore[attr-defined]
    sys.modules["homeassistant.components.sensor"] = ha_sensor

    ha_btn = types.ModuleType("homeassistant.components.button")

    class ButtonDeviceClass(StrEnum):
        RESTART = "restart"

    class ButtonEntity:
        pass

    ha_btn.ButtonDeviceClass = ButtonDeviceClass  # type: ignore[attr-defined]
    ha_btn.ButtonEntity = ButtonEntity  # type: ignore[attr-defined]
    sys.modules["homeassistant.components.button"] = ha_btn


_install_ha_stubs_if_missing()

from custom_components.vista_ecp_bridge import (  # noqa: E402
    alarm_control_panel,
    binary_sensor,
    button,
    sensor,
)
from custom_components.vista_ecp_bridge.config_flow import (  # noqa: E402
    VistaEcpBridgeConfigFlow,
)
from custom_components.vista_ecp_bridge.const import (  # noqa: E402
    CONF_API_PASSWORD,
    DOMAIN,
    EVENT_FUNCTION_DUMP,
)
from custom_components.vista_ecp_bridge.coordinator import (  # noqa: E402
    VistaEcpDataUpdateCoordinator,
)
from custom_components.vista_ecp_bridge.api import VistaEcpBridgeApiClient  # noqa: E402
from homeassistant.config_entries import ConfigEntry  # noqa: E402
from homeassistant.const import CONF_HOST, CONF_PORT  # noqa: E402
from homeassistant.core import HomeAssistant  # noqa: E402


class _MockBridgeServer:
    def __init__(self, password: str = "secret123") -> None:
        self.password = password
        self.state = "disarmed"
        self.zone2_open = True
        self.commands: list[dict[str, Any]] = []
        self.reboots: list[dict[str, Any]] = []

        parent = self

        class Handler(BaseHTTPRequestHandler):
            def log_message(self, fmt: str, *args: Any) -> None:
                pass

            def _check_auth(self) -> bool:
                if self.headers.get("X-API-Password", "") != parent.password:
                    self.send_response(401)
                    self.send_header("Content-Type", "application/json")
                    self.end_headers()
                    self.wfile.write(b'{"ok":false,"error":"invalid_api_password"}')
                    return False
                return True

            def _send_json(self, code: int, obj: dict[str, Any]) -> None:
                body = json.dumps(obj).encode("utf-8")
                self.send_response(code)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def do_GET(self) -> None:
                if not self._check_auth():
                    return
                if self.path.startswith("/api/status"):
                    self._send_json(
                        200,
                        {
                            "ok": True,
                            "led_state": "solid_green",
                            "network": {
                                "hostname": "adthack",
                                "sta_mac": "40:4C:CA:55:6C:CC",
                                "ip": "127.0.0.1",
                            },
                            "panel": {
                                "state": parent.state,
                                "ecp_synced": True,
                                "ready": not parent.zone2_open,
                                "disarmed": parent.state == "disarmed",
                                "armed_away": parent.state == "armed_away",
                                "armed_home": parent.state == "armed_home",
                                "armed_night": parent.state == "armed_night",
                                "triggered": False,
                                "chime": True,
                                "ac_power": True,
                                "low_battery": False,
                                "check_trouble": False,
                                "trouble": False,
                                "bypass": False,
                                "in_programming": False,
                                "line1": "FAULT 02 FRONT  ",
                                "line2": "DOOR            ",
                                "captured_installer_code": "6321",
                                "rx_frames": 42,
                                "tx_frames": 3,
                            },
                            "zones": [
                                {"zone": 1, "open": False, "bypass": False, "check": False, "alarm": False, "fault_count": 0, "updated_ms": 0},
                                {"zone": 2, "open": parent.zone2_open, "bypass": False, "check": False, "alarm": False, "fault_count": 1, "updated_ms": 1500},
                            ],
                        },
                    )
                elif self.path.startswith("/api/function-dump"):
                    self._send_json(
                        200,
                        {
                            "report_type": "vista20p_adt_ecp_function_dump",
                            "firmware_version": "1.0.0-esp32c6",
                            "device_identity": {"sta_mac": "40:4C:CA:55:6C:CC"},
                            "arm_disarm_capabilities": {"current_state": parent.state},
                            "zone_telemetry": [{"zone": 1}, {"zone": 2}],
                            "passcode_management": {"captured_installer_code": "6321"},
                        },
                    )
                else:
                    self._send_json(404, {"ok": False})

            def do_POST(self) -> None:
                if not self._check_auth():
                    return
                n = int(self.headers.get("Content-Length", "0"))
                body = json.loads(self.rfile.read(n).decode("utf-8") or "{}")
                if self.path.startswith("/api/command"):
                    parent.commands.append(body)
                    act = body.get("action")
                    action_to_state = {
                        "arm_away": "armed_away",
                        "arm_home": "armed_home",
                        "arm_night": "armed_night",
                        "disarm": "disarmed",
                    }
                    if act in action_to_state:
                        parent.state = action_to_state[act]
                    self._send_json(200, {"ok": True, "pending_keys": 5})
                elif self.path.startswith("/api/reboot"):
                    parent.reboots.append(body)
                    self._send_json(200, {"ok": True})
                else:
                    self._send_json(404, {"ok": False})

        self._httpd = HTTPServer(("127.0.0.1", 0), Handler)
        self.port = self._httpd.server_address[1]
        self._thread = threading.Thread(target=self._httpd.serve_forever, daemon=True)

    def start(self) -> None:
        self._thread.start()

    def stop(self) -> None:
        self._httpd.shutdown()
        self._httpd.server_close()


class TestVistaEcpHomeAssistantIntegration(unittest.TestCase):
    def setUp(self) -> None:
        self.mock = _MockBridgeServer(password="secret123")
        self.mock.start()

    def tearDown(self) -> None:
        self.mock.stop()

    def test_config_flow_auth_and_success(self) -> None:
        async def _run() -> None:
            hass = HomeAssistant()
            flow = VistaEcpBridgeConfigFlow()
            flow.hass = hass

            # Wrong password -> invalid_auth
            bad = await flow.async_step_user(
                {
                    CONF_HOST: "127.0.0.1",
                    CONF_PORT: self.mock.port,
                    CONF_API_PASSWORD: "wrong",
                }
            )
            self.assertEqual(bad["type"], "form")
            self.assertEqual(bad["errors"]["base"], "invalid_auth")

            # Correct password -> create_entry with normalized MAC unique_id
            good = await flow.async_step_user(
                {
                    CONF_HOST: "127.0.0.1",
                    CONF_PORT: self.mock.port,
                    CONF_API_PASSWORD: "secret123",
                }
            )
            self.assertEqual(good["type"], "create_entry")
            self.assertEqual(flow.unique_id, "40:4c:ca:55:6c:cc")
            self.assertEqual(good["title"], "VISTA ECP Bridge (adthack)")

        asyncio.run(_run())

    def test_entities_and_actions_end_to_end(self) -> None:
        async def _run() -> None:
            hass = HomeAssistant()
            entry = ConfigEntry(
                "entry_1",
                {
                    CONF_HOST: "127.0.0.1",
                    CONF_PORT: self.mock.port,
                    CONF_API_PASSWORD: "secret123",
                },
            )
            client = VistaEcpBridgeApiClient(
                host="127.0.0.1", port=self.mock.port, api_password="secret123"
            )
            coord = VistaEcpDataUpdateCoordinator(hass, client, entry.entry_id)
            await coord.async_config_entry_first_refresh()
            hass.data[DOMAIN] = {entry.entry_id: coord}

            acp_entities: list[Any] = []
            bs_entities: list[Any] = []
            s_entities: list[Any] = []
            btn_entities: list[Any] = []

            await alarm_control_panel.async_setup_entry(hass, entry, acp_entities.extend)
            await binary_sensor.async_setup_entry(hass, entry, bs_entities.extend)
            await sensor.async_setup_entry(hass, entry, s_entities.extend)
            await button.async_setup_entry(hass, entry, btn_entities.extend)

            panel = acp_entities[0]
            self.assertEqual(str(panel.alarm_state), "disarmed")

            # Arm Away -> updates mock server & refreshes coordinator state
            await panel.async_alarm_arm_away("1234")
            self.assertEqual(str(panel.alarm_state), "armed_away")
            self.assertEqual(self.mock.commands[-1]["action"], "arm_away")
            self.assertEqual(self.mock.commands[-1]["code"], "1234")

            # Disarm -> returns to disarmed
            await panel.async_alarm_disarm("1234")
            self.assertEqual(str(panel.alarm_state), "disarmed")

            # Verify Zone 1 closed, Zone 2 open
            zone_map = {e._attr_name: e for e in bs_entities if hasattr(e, "_zone_number")}
            self.assertFalse(zone_map["Zone 01"].is_on)
            self.assertTrue(zone_map["Zone 02"].is_on)

            # Verify sensors (Keypad Line 1, Trouble, Installer Code)
            s_map = {e._attr_name: e for e in s_entities}
            self.assertEqual(s_map["Keypad Line 1"].native_value, "FAULT 02 FRONT")
            self.assertEqual(s_map["System Trouble Status"].native_value, "OK")
            self.assertEqual(s_map["Captured Installer Code"].native_value, "6321")

            # Press Reboot Panel and Dump Functions buttons
            btn_map = {e._attr_name: e for e in btn_entities}
            await btn_map["Reboot Panel"].async_press()
            self.assertEqual(len(self.mock.reboots), 1)
            self.assertFalse(self.mock.reboots[0]["installer_entry"])

            await btn_map["Dump Functions"].async_press()
            self.assertEqual(len(hass.bus.events), 1)
            self.assertEqual(hass.bus.events[0][0], EVENT_FUNCTION_DUMP)
            self.assertEqual(
                hass.bus.events[0][1]["captured_installer_code"], "6321"
            )

        asyncio.run(_run())


if __name__ == "__main__":
    unittest.main()
