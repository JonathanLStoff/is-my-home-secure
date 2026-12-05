#pragma once

#include <ArduinoJson.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace vista {

static constexpr const char* kConfigBackupSchema = "vista_ecp_bridge_config_v1";
static constexpr uint32_t kConfigBackupVersion = 1;

struct BridgeConfig {
  // Wi-Fi Station & Fallback AP
  char wifi_ssid[64] = "";
  char wifi_password[64] = "";
  char hostname[32] = "adthack";
  char ap_ssid[32] = "adt-hack";

  // API authentication (used by Home Assistant integration via X-API-Password)
  char api_password[64] = "adthack";
  char ota_password[64] = "12345678FUCKU";

  // ECP Hardware & Protocol
  uint8_t rx_pin = 4;
  uint8_t tx_pin = 5;
  uint8_t monitor_pin = 10;
  uint8_t led_pin = 8;
  uint8_t reboot_pin = 6;
  uint8_t keypad_addr = 17;

  bool invert_rx = true;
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

inline void copyConfigStr(char* dst, size_t dst_size, const char* src) {
  if (!dst || dst_size == 0) return;
  if (!src) {
    dst[0] = '\0';
    return;
  }
  strncpy(dst, src, dst_size - 1);
  dst[dst_size - 1] = '\0';
}

inline void sanitizeConfig(BridgeConfig& cfg) {
  if (cfg.hostname[0] == '\0') {
    copyConfigStr(cfg.hostname, sizeof(cfg.hostname), "adthack");
  }
  if (cfg.ap_ssid[0] == '\0') {
    copyConfigStr(cfg.ap_ssid, sizeof(cfg.ap_ssid), "adt-hack");
  }
  if (cfg.keypad_addr < 16 || cfg.keypad_addr > 23) {
    cfg.keypad_addr = 17;
  }
  if (cfg.rx_pin > 30) cfg.rx_pin = 4;
  if (cfg.tx_pin > 30) cfg.tx_pin = 5;
  if (cfg.monitor_pin > 30) cfg.monitor_pin = 10;
  if (cfg.led_pin > 30) cfg.led_pin = 8;
  if (cfg.reboot_pin > 30) cfg.reboot_pin = 6;
  if (cfg.reboot_pulse_ms < 500 || cfg.reboot_pulse_ms > 30000) {
    cfg.reboot_pulse_ms = 5000;
  }
  if (cfg.mqtt_port == 0) {
    cfg.mqtt_port = 1883;
  }
  if (cfg.mqtt_client_id[0] == '\0') {
    copyConfigStr(cfg.mqtt_client_id, sizeof(cfg.mqtt_client_id),
                  "adthack-esp32c6");
  }
  if (cfg.mqtt_prefix[0] == '\0') {
    copyConfigStr(cfg.mqtt_prefix, sizeof(cfg.mqtt_prefix), "adthack");
  }
}

namespace detail {

inline uint32_t crc32Update(uint32_t crc, const uint8_t* data, size_t len) {
  for (size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (int bit = 0; bit < 8; ++bit) {
      if (crc & 1U) {
        crc = (crc >> 1) ^ 0xEDB88320U;
      } else {
        crc >>= 1;
      }
    }
  }
  return crc;
}

inline uint32_t crc32UpdateStr(uint32_t crc, const char* s) {
  const char* v = s ? s : "";
  crc = crc32Update(crc, reinterpret_cast<const uint8_t*>(v), strlen(v));
  const uint8_t sep = 0x1F;
  return crc32Update(crc, &sep, 1);
}

inline uint32_t crc32UpdateU32(uint32_t crc, uint32_t v) {
  uint8_t b[4] = {
      static_cast<uint8_t>(v & 0xFFU),
      static_cast<uint8_t>((v >> 8) & 0xFFU),
      static_cast<uint8_t>((v >> 16) & 0xFFU),
      static_cast<uint8_t>((v >> 24) & 0xFFU),
  };
  return crc32Update(crc, b, sizeof(b));
}

}  // namespace detail

inline uint32_t computeConfigCrc32(const BridgeConfig& cfg) {
  uint32_t crc = 0xFFFFFFFFU;
  crc = detail::crc32UpdateStr(crc, kConfigBackupSchema);
  crc = detail::crc32UpdateU32(crc, kConfigBackupVersion);

  crc = detail::crc32UpdateStr(crc, cfg.wifi_ssid);
  crc = detail::crc32UpdateStr(crc, cfg.wifi_password);
  crc = detail::crc32UpdateStr(crc, cfg.hostname);
  crc = detail::crc32UpdateStr(crc, cfg.ap_ssid);
  crc = detail::crc32UpdateStr(crc, cfg.api_password);
  crc = detail::crc32UpdateStr(crc, cfg.ota_password);

  crc = detail::crc32UpdateU32(crc, cfg.rx_pin);
  crc = detail::crc32UpdateU32(crc, cfg.tx_pin);
  crc = detail::crc32UpdateU32(crc, cfg.monitor_pin);
  crc = detail::crc32UpdateU32(crc, cfg.led_pin);
  crc = detail::crc32UpdateU32(crc, cfg.reboot_pin);
  crc = detail::crc32UpdateU32(crc, cfg.keypad_addr);
  crc = detail::crc32UpdateU32(crc, cfg.invert_rx ? 1U : 0U);
  crc = detail::crc32UpdateU32(crc, cfg.invert_tx ? 1U : 0U);
  crc = detail::crc32UpdateU32(crc, cfg.invert_mon ? 1U : 0U);
  crc = detail::crc32UpdateU32(crc, cfg.reboot_active_high ? 1U : 0U);
  crc = detail::crc32UpdateU32(crc, cfg.reboot_pulse_ms);
  crc = detail::crc32UpdateU32(crc, cfg.led_order_grb ? 1U : 0U);

  crc = detail::crc32UpdateU32(crc, cfg.mqtt_enabled ? 1U : 0U);
  crc = detail::crc32UpdateStr(crc, cfg.mqtt_host);
  crc = detail::crc32UpdateU32(crc, cfg.mqtt_port);
  crc = detail::crc32UpdateStr(crc, cfg.mqtt_user);
  crc = detail::crc32UpdateStr(crc, cfg.mqtt_password);
  crc = detail::crc32UpdateStr(crc, cfg.mqtt_client_id);
  crc = detail::crc32UpdateStr(crc, cfg.mqtt_prefix);

  return crc ^ 0xFFFFFFFFU;
}

inline void formatCrc32Hex(uint32_t crc, char out_hex[9]) {
  snprintf(out_hex, 9, "%08X", static_cast<unsigned>(crc));
}

inline void populateConfigBackupDoc(JsonDocument& doc, const BridgeConfig& raw_cfg,
                                    const char* sta_mac = "",
                                    uint32_t uptime_ms = 0) {
  BridgeConfig cfg = raw_cfg;
  sanitizeConfig(cfg);
  char crc_hex[9];
  formatCrc32Hex(computeConfigCrc32(cfg), crc_hex);

  doc["schema"] = kConfigBackupSchema;
  doc["version"] = kConfigBackupVersion;
  doc["crc32"] = crc_hex;

  JsonObject dev = doc["device"].to<JsonObject>();
  dev["board"] = "esp32c6";
  dev["sta_mac"] = sta_mac ? sta_mac : "";
  dev["exported_uptime_ms"] = uptime_ms;

  JsonObject wifi = doc["wifi"].to<JsonObject>();
  wifi["ssid"] = cfg.wifi_ssid;
  wifi["password"] = cfg.wifi_password;
  wifi["hostname"] = cfg.hostname;
  wifi["ap_ssid"] = cfg.ap_ssid;

  JsonObject auth = doc["auth"].to<JsonObject>();
  auth["api_password"] = cfg.api_password;
  auth["ota_password"] = cfg.ota_password;

  JsonObject hw = doc["hardware"].to<JsonObject>();
  hw["rx_pin"] = cfg.rx_pin;
  hw["tx_pin"] = cfg.tx_pin;
  hw["monitor_pin"] = cfg.monitor_pin;
  hw["led_pin"] = cfg.led_pin;
  hw["reboot_pin"] = cfg.reboot_pin;
  hw["keypad_addr"] = cfg.keypad_addr;
  hw["invert_rx"] = cfg.invert_rx;
  hw["invert_tx"] = cfg.invert_tx;
  hw["invert_mon"] = cfg.invert_mon;
  hw["reboot_active_high"] = cfg.reboot_active_high;
  hw["reboot_pulse_ms"] = cfg.reboot_pulse_ms;
  hw["led_order_grb"] = cfg.led_order_grb;

  JsonObject mq = doc["mqtt"].to<JsonObject>();
  mq["enabled"] = cfg.mqtt_enabled;
  mq["host"] = cfg.mqtt_host;
  mq["port"] = cfg.mqtt_port;
  mq["user"] = cfg.mqtt_user;
  mq["password"] = cfg.mqtt_password;
  mq["client_id"] = cfg.mqtt_client_id;
  mq["prefix"] = cfg.mqtt_prefix;
}

inline size_t serializeConfigBackup(const BridgeConfig& cfg,
                                    const char* sta_mac, uint32_t uptime_ms,
                                    char* out, size_t out_size,
                                    bool pretty = false) {
  if (!out || out_size == 0) return 0;
  JsonDocument doc;
  populateConfigBackupDoc(doc, cfg, sta_mac, uptime_ms);
  size_t n = pretty ? serializeJsonPretty(doc, out, out_size)
                    : serializeJson(doc, out, out_size);
  if (n < out_size) {
    out[n] = '\0';
  } else {
    out[out_size - 1] = '\0';
  }
  return n;
}

inline bool deserializeConfigBackup(const char* json, size_t json_len,
                                    BridgeConfig& out_cfg, char* err_buf,
                                    size_t err_buf_size,
                                    bool strict_crc = true) {
  auto setErr = [&](const char* msg) {
    copyConfigStr(err_buf, err_buf_size, msg);
    return false;
  };

  if (!json || json_len == 0) {
    return setErr("empty_backup_payload");
  }

  JsonDocument doc;
  DeserializationError derr = deserializeJson(doc, json, json_len);
  if (derr != DeserializationError::Ok || !doc.is<JsonObject>()) {
    return setErr("invalid_backup_json");
  }

  const char* schema = doc["schema"] | "";
  if (strcmp(schema, kConfigBackupSchema) != 0) {
    return setErr("unsupported_backup_schema");
  }
  uint32_t ver = doc["version"] | 0U;
  if (ver != kConfigBackupVersion) {
    return setErr("unsupported_backup_version");
  }

  BridgeConfig cand = out_cfg;

  if (doc["wifi"].is<JsonObject>()) {
    JsonObject w = doc["wifi"];
    if (w["ssid"].is<const char*>()) {
      copyConfigStr(cand.wifi_ssid, sizeof(cand.wifi_ssid), w["ssid"]);
    }
    if (w["password"].is<const char*>()) {
      copyConfigStr(cand.wifi_password, sizeof(cand.wifi_password),
                    w["password"]);
    }
    if (w["hostname"].is<const char*>()) {
      copyConfigStr(cand.hostname, sizeof(cand.hostname), w["hostname"]);
    }
    if (w["ap_ssid"].is<const char*>()) {
      copyConfigStr(cand.ap_ssid, sizeof(cand.ap_ssid), w["ap_ssid"]);
    }
  }

  if (doc["auth"].is<JsonObject>()) {
    JsonObject a = doc["auth"];
    if (a["api_password"].is<const char*>()) {
      copyConfigStr(cand.api_password, sizeof(cand.api_password),
                    a["api_password"]);
    }
    if (a["ota_password"].is<const char*>()) {
      copyConfigStr(cand.ota_password, sizeof(cand.ota_password),
                    a["ota_password"]);
    }
  }

  if (doc["hardware"].is<JsonObject>()) {
    JsonObject h = doc["hardware"];
    cand.rx_pin = h["rx_pin"] | cand.rx_pin;
    cand.tx_pin = h["tx_pin"] | cand.tx_pin;
    cand.monitor_pin = h["monitor_pin"] | cand.monitor_pin;
    cand.led_pin = h["led_pin"] | cand.led_pin;
    cand.reboot_pin = h["reboot_pin"] | cand.reboot_pin;
    cand.keypad_addr = h["keypad_addr"] | cand.keypad_addr;
    cand.invert_rx = h["invert_rx"] | cand.invert_rx;
    cand.invert_tx = h["invert_tx"] | cand.invert_tx;
    cand.invert_mon = h["invert_mon"] | cand.invert_mon;
    cand.reboot_active_high = h["reboot_active_high"] | cand.reboot_active_high;
    cand.reboot_pulse_ms = h["reboot_pulse_ms"] | cand.reboot_pulse_ms;
    cand.led_order_grb = h["led_order_grb"] | cand.led_order_grb;
  }

  if (doc["mqtt"].is<JsonObject>()) {
    JsonObject m = doc["mqtt"];
    cand.mqtt_enabled = m["enabled"] | cand.mqtt_enabled;
    if (m["host"].is<const char*>()) {
      copyConfigStr(cand.mqtt_host, sizeof(cand.mqtt_host), m["host"]);
    }
    cand.mqtt_port = m["port"] | cand.mqtt_port;
    if (m["user"].is<const char*>()) {
      copyConfigStr(cand.mqtt_user, sizeof(cand.mqtt_user), m["user"]);
    }
    if (m["password"].is<const char*>()) {
      copyConfigStr(cand.mqtt_password, sizeof(cand.mqtt_password),
                    m["password"]);
    }
    if (m["client_id"].is<const char*>()) {
      copyConfigStr(cand.mqtt_client_id, sizeof(cand.mqtt_client_id),
                    m["client_id"]);
    }
    if (m["prefix"].is<const char*>()) {
      copyConfigStr(cand.mqtt_prefix, sizeof(cand.mqtt_prefix), m["prefix"]);
    }
  }

  sanitizeConfig(cand);

  const char* supplied_crc = doc["crc32"] | "";
  if (strict_crc || supplied_crc[0] != '\0') {
    if (strlen(supplied_crc) != 8) {
      return setErr("missing_or_malformed_crc32");
    }
    char expected_crc[9];
    formatCrc32Hex(computeConfigCrc32(cand), expected_crc);
    bool match = true;
    for (int i = 0; i < 8; ++i) {
      char a = supplied_crc[i];
      char b = expected_crc[i];
      if (a >= 'a' && a <= 'f') a = static_cast<char>(a - 'a' + 'A');
      if (a != b) {
        match = false;
        break;
      }
    }
    if (!match) {
      return setErr("crc32_mismatch");
    }
  }

  out_cfg = cand;
  copyConfigStr(err_buf, err_buf_size, "");
  return true;
}

}  // namespace vista
