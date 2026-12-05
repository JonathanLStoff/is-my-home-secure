"""Constants for the VISTA-20P & ADT ECP Bridge Home Assistant integration."""

from __future__ import annotations

DOMAIN = "vista_ecp_bridge"

CONF_API_PASSWORD = "api_password"
CONF_DEFAULT_PIN = "default_pin"

DEFAULT_NAME = "VISTA-20P ECP Bridge"
DEFAULT_HOST = "adthack.local"
DEFAULT_PORT = 8080
DEFAULT_API_PASSWORD = "adthack"
DEFAULT_SCAN_INTERVAL = 3

EVENT_FUNCTION_DUMP = f"{DOMAIN}_function_dump"

SERVICE_SEND_KEYS = "send_keys"
SERVICE_REBOOT_PANEL = "reboot_panel"
SERVICE_DUMP_FUNCTIONS = "dump_functions"
SERVICE_BYPASS_ZONE = "bypass_zone"
SERVICE_TOGGLE_CHIME = "toggle_chime"
SERVICE_CAPTURE_INSTALLER_CODE = "capture_installer_code"
SERVICE_SET_USER_CODE = "set_user_code"
SERVICE_DELETE_USER_CODE = "delete_user_code"
SERVICE_DISABLE_DIALER = "disable_dialer"

PLATFORMS: list[str] = [
    "alarm_control_panel",
    "binary_sensor",
    "sensor",
    "switch",
    "button",
]
