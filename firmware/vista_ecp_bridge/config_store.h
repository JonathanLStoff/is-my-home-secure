#pragma once

#include <Arduino.h>
#include <Preferences.h>

#include "config_backup.h"

namespace vista {

class ConfigStore {
 public:
  bool load(BridgeConfig& cfg) {
    Preferences prefs;
    if (!prefs.begin("vista_cfg", true)) {
      sanitizeConfig(cfg);
      return false;
    }

    bool has_keys = prefs.isKey("cfg_crc") || prefs.isKey("hostname") ||
                    prefs.isKey("wifi_ssid");
    BridgeConfig loaded = cfg;
    readStr(prefs, "wifi_ssid", loaded.wifi_ssid, sizeof(loaded.wifi_ssid));
    readStr(prefs, "wifi_pass", loaded.wifi_password,
            sizeof(loaded.wifi_password));
    readStr(prefs, "hostname", loaded.hostname, sizeof(loaded.hostname));
    readStr(prefs, "ap_ssid", loaded.ap_ssid, sizeof(loaded.ap_ssid));
    readStr(prefs, "api_pass", loaded.api_password,
            sizeof(loaded.api_password));
    readStr(prefs, "ota_pass", loaded.ota_password,
            sizeof(loaded.ota_password));

    loaded.rx_pin = prefs.getUChar("rx_pin", loaded.rx_pin);
    loaded.tx_pin = prefs.getUChar("tx_pin", loaded.tx_pin);
    loaded.monitor_pin = prefs.getUChar("mon_pin", loaded.monitor_pin);
    loaded.led_pin = prefs.getUChar("led_pin", loaded.led_pin);
    loaded.keypad_addr = prefs.getUChar("kp_addr", loaded.keypad_addr);
    loaded.invert_rx = prefs.getBool("inv_rx", loaded.invert_rx);
    loaded.invert_tx = prefs.getBool("inv_tx", loaded.invert_tx);
    loaded.invert_mon = prefs.getBool("inv_mon", loaded.invert_mon);
    loaded.reboot_pin = prefs.getUChar("reb_pin", loaded.reboot_pin);
    loaded.reboot_active_high =
        prefs.getBool("reb_hi", loaded.reboot_active_high);
    loaded.reboot_pulse_ms = prefs.getULong("reb_ms", loaded.reboot_pulse_ms);
    loaded.led_order_grb = prefs.getBool("led_grb", loaded.led_order_grb);

    loaded.mqtt_enabled = prefs.getBool("mqtt_en", loaded.mqtt_enabled);
    readStr(prefs, "mqtt_host", loaded.mqtt_host, sizeof(loaded.mqtt_host));
    loaded.mqtt_port = prefs.getUShort("mqtt_port", loaded.mqtt_port);
    readStr(prefs, "mqtt_user", loaded.mqtt_user, sizeof(loaded.mqtt_user));
    readStr(prefs, "mqtt_pass", loaded.mqtt_password,
            sizeof(loaded.mqtt_password));
    readStr(prefs, "mqtt_cid", loaded.mqtt_client_id,
            sizeof(loaded.mqtt_client_id));
    readStr(prefs, "mqtt_pfx", loaded.mqtt_prefix, sizeof(loaded.mqtt_prefix));
    sanitizeConfig(loaded);

    uint32_t stored_crc = prefs.getULong("cfg_crc", 0U);
    uint32_t actual_crc = computeConfigCrc32(loaded);
    String backup_snap = prefs.getString("backup_json", "");
    prefs.end();

    if (has_keys && (stored_crc == 0U || stored_crc == actual_crc)) {
      cfg = loaded;
      return true;
    }

    // Self-heal from redundant serialized NVS snapshot if key table was partial/corrupted
    if (backup_snap.length() > 0) {
      char err[48] = "";
      BridgeConfig recovered = cfg;
      if (deserializeConfigBackup(backup_snap.c_str(), backup_snap.length(),
                                  recovered, err, sizeof(err), true)) {
        Serial.println(
            "[CFG] Recovered configuration from redundant NVS backup snapshot");
        cfg = recovered;
        save(cfg);
        return true;
      }
    }

    cfg = loaded;
    return has_keys;
  }

  bool save(const BridgeConfig& raw_cfg) {
    BridgeConfig cfg = raw_cfg;
    sanitizeConfig(cfg);

    Preferences prefs;
    if (!prefs.begin("vista_cfg", false)) {
      return false;
    }
    prefs.putString("wifi_ssid", cfg.wifi_ssid);
    prefs.putString("wifi_pass", cfg.wifi_password);
    prefs.putString("hostname", cfg.hostname);
    prefs.putString("ap_ssid", cfg.ap_ssid);
    prefs.putString("api_pass", cfg.api_password);
    prefs.putString("ota_pass", cfg.ota_password);

    prefs.putUChar("rx_pin", cfg.rx_pin);
    prefs.putUChar("tx_pin", cfg.tx_pin);
    prefs.putUChar("mon_pin", cfg.monitor_pin);
    prefs.putUChar("led_pin", cfg.led_pin);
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

    uint32_t crc = computeConfigCrc32(cfg);
    prefs.putULong("cfg_crc", crc);

    char snap[1536];
    if (serializeConfigBackup(cfg, "", 0, snap, sizeof(snap), false) > 0) {
      prefs.putString("backup_json", snap);
    }
    prefs.end();
    return true;
  }

  bool factoryReset(BridgeConfig& cfg) {
    Preferences prefs;
    if (prefs.begin("vista_cfg", false)) {
      prefs.clear();
      prefs.end();
    }
    cfg = BridgeConfig{};
    return save(cfg);
  }

 private:
  static void readStr(Preferences& prefs, const char* key, char* dst,
                      size_t dst_len) {
    if (!prefs.isKey(key)) return;
    String val = prefs.getString(key, "");
    copyConfigStr(dst, dst_len, val.c_str());
  }
};

}  // namespace vista
