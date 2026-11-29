#pragma once

#include <Arduino.h>
#include <Preferences.h>

namespace vista {

struct BridgeConfig {
  // Wi-Fi Station
  char wifi_ssid[64] = "";
  char wifi_password[64] = "";
  char hostname[32] = "adthack";
  char ap_ssid[32] = "adt-hack";

  // API authentication (used by Home Assistant integration via X-API-Password)
  char api_password[64] = "adthack";

  // ECP Hardware & Protocol
  uint8_t rx_pin = 4;
  uint8_t tx_pin = 5;
  uint8_t monitor_pin = 10;
  uint8_t led_pin = 8;
  uint8_t reboot_pin = 6;
  uint8_t keypad_addr = 17;

  bool invert_rx = false;
  bool invert_tx = true;
  bool invert_mon = false;
  bool reboot_active_high = true;
  uint32_t reboot_pulse_ms = 5000;
  bool led_order_grb = true;

  // MQTT Client
  bool mqtt_enabled = false;
  char mqtt_host[64] = "";
  uint16_t mqtt_port = 1883;
  char mqtt_user[48] = "";
  char mqtt_password[64] = "";
  char mqtt_client_id[48] = "adthack-esp32c6";
  char mqtt_prefix[32] = "adthack";
};

class ConfigStore {
 public:
  void load(BridgeConfig& cfg) {
    Preferences prefs;
    if (!prefs.begin("vista_cfg", true)) {
      return;
    }
    readStr(prefs, "wifi_ssid", cfg.wifi_ssid, sizeof(cfg.wifi_ssid));
    readStr(prefs, "wifi_pass", cfg.wifi_password, sizeof(cfg.wifi_password));
    readStr(prefs, "hostname", cfg.hostname, sizeof(cfg.hostname));
    readStr(prefs, "api_pass", cfg.api_password, sizeof(cfg.api_password));

    cfg.keypad_addr = prefs.getUChar("kp_addr", cfg.keypad_addr);
    cfg.invert_rx = prefs.getBool("inv_rx", cfg.invert_rx);
    cfg.invert_tx = prefs.getBool("inv_tx", cfg.invert_tx);
    cfg.invert_mon = prefs.getBool("inv_mon", cfg.invert_mon);
    cfg.reboot_pin = prefs.getUChar("reb_pin", cfg.reboot_pin);
    cfg.reboot_active_high = prefs.getBool("reb_hi", cfg.reboot_active_high);
    cfg.reboot_pulse_ms = prefs.getULong("reb_ms", cfg.reboot_pulse_ms);
    cfg.led_order_grb = prefs.getBool("led_grb", cfg.led_order_grb);

    cfg.mqtt_enabled = prefs.getBool("mqtt_en", cfg.mqtt_enabled);
    readStr(prefs, "mqtt_host", cfg.mqtt_host, sizeof(cfg.mqtt_host));
    cfg.mqtt_port = prefs.getUShort("mqtt_port", cfg.mqtt_port);
    readStr(prefs, "mqtt_user", cfg.mqtt_user, sizeof(cfg.mqtt_user));
    readStr(prefs, "mqtt_pass", cfg.mqtt_password, sizeof(cfg.mqtt_password));
    readStr(prefs, "mqtt_cid", cfg.mqtt_client_id, sizeof(cfg.mqtt_client_id));
    readStr(prefs, "mqtt_pfx", cfg.mqtt_prefix, sizeof(cfg.mqtt_prefix));
    prefs.end();
  }

  void save(const BridgeConfig& cfg) {
    Preferences prefs;
    if (!prefs.begin("vista_cfg", false)) {
      return;
    }
    prefs.putString("wifi_ssid", cfg.wifi_ssid);
    prefs.putString("wifi_pass", cfg.wifi_password);
    prefs.putString("hostname", cfg.hostname);
    prefs.putString("api_pass", cfg.api_password);

    prefs.putUChar("kp_addr", cfg.keypad_addr);
    prefs.putBool("inv_rx", cfg.invert_rx);
    prefs.putBool("inv_tx", cfg.invert_tx);
    prefs.putBool("inv_mon", cfg.invert_mon);
    prefs.putUChar("reb_pin", cfg.reboot_pin);
    prefs.putBool("reb_hi", cfg.reboot_active_high);
    prefs.putULong("reb_ms", cfg.reboot_pulse_ms);
    prefs.putBool("led_grb", cfg.led_order_grb);

    prefs.putBool("mqtt_en", cfg.mqtt_enabled);
    prefs.putString("mqtt_host", cfg.mqtt_host);
    prefs.putUShort("mqtt_port", cfg.mqtt_port);
    prefs.putString("mqtt_user", cfg.mqtt_user);
    prefs.putString("mqtt_pass", cfg.mqtt_password);
    prefs.putString("mqtt_cid", cfg.mqtt_client_id);
    prefs.putString("mqtt_pfx", cfg.mqtt_prefix);
    prefs.end();
  }

 private:
  static void readStr(Preferences& prefs, const char* key, char* dst,
                      size_t dst_len) {
    if (!prefs.isKey(key)) return;
    String val = prefs.getString(key, "");
    strncpy(dst, val.c_str(), dst_len - 1);
    dst[dst_len - 1] = '\0';
  }
};

}  // namespace vista
