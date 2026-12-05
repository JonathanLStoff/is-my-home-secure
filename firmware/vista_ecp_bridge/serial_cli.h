#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include "soc/soc_caps.h"

#if SOC_USB_SERIAL_JTAG_SUPPORTED
#include "HWCDC.h"
#endif

#include "config_store.h"
#include "ecp_hardware.h"
#include "ecp_protocol.h"
#include "mqtt_bus.h"
#include "network_mgr.h"
#include "status_led.h"

namespace vista {

// Mirrors output and accepts line-oriented commands across BOTH ESP32-C6 USB-C ports
// (UART0 CH343 bridge AND native USB Serial/JTAG HWCDC) without blocking when unplugged.
class SerialCli {
 public:
  void begin(BridgeConfig* cfg, ConfigStore* store, EcpEngine* engine,
             EcpHardware* hw, NetworkManager* net, MqttBus* mqtt,
             StatusLed* led) {
    cfg_ = cfg;
    store_ = store;
    engine_ = engine;
    hw_ = hw;
    net_ = net;
    mqtt_ = mqtt;
    led_ = led;

#if SOC_USB_SERIAL_JTAG_SUPPORTED
#if ARDUINO_USB_MODE && ARDUINO_USB_CDC_ON_BOOT
    // Serial is HWCDC; also bring up UART0 on the secondary USB-C port
    Serial.setTxTimeoutMs(0);
    Serial0.begin(115200);
    alt_stream_ = &Serial0;
#else
    // Serial is UART0; also bring up native USB Serial/JTAG on the USB port
    aux_usb_cdc_.setTxTimeoutMs(0);
    aux_usb_cdc_.begin(115200);
    alt_stream_ = &aux_usb_cdc_;
    alt_is_hwcdc_ = true;
#endif
#endif
  }

  void printlnBoth(const char* line) {
    if (!line) return;
    Serial.println(line);
    writeAltLine(line);
  }

  void poll() {
    pollStream(Serial, line_primary_, len_primary_, in_block_primary_);
    if (alt_stream_) {
      if (!alt_is_hwcdc_ || isAltConnected()) {
        pollStream(*alt_stream_, line_alt_, len_alt_, in_block_alt_);
      }
    }
  }

 private:
  static constexpr size_t kLineCap = 2048;

  bool isAltConnected() const {
#if SOC_USB_SERIAL_JTAG_SUPPORTED && !(ARDUINO_USB_MODE && ARDUINO_USB_CDC_ON_BOOT)
    return HWCDC::isPlugged();
#else
    return alt_stream_ != nullptr;
#endif
  }

  void writeAltLine(const char* line) {
    if (!alt_stream_) return;
    if (alt_is_hwcdc_ && !isAltConnected()) return;
    alt_stream_->println(line);
  }

  void pollStream(Stream& io, char* buf, size_t& len, bool& in_block) {
    while (io.available() > 0) {
      int ch = io.read();
      if (ch < 0) break;
      if (ch == '\r') continue;
      if (ch == '\n') {
        buf[len] = '\0';
        handleLine(io, buf, in_block);
        len = 0;
        continue;
      }
      if (len + 1 < kLineCap) {
        buf[len++] = static_cast<char>(ch);
      }
    }
  }

  void handleLine(Stream& io, const char* raw_line, bool& in_block) {
    while (*raw_line == ' ' || *raw_line == '\t') ++raw_line;
    if (*raw_line == '\0') return;

    if (strcmp(raw_line, "BEGIN_VISTA_CONFIG_BACKUP") == 0) {
      in_block = true;
      block_json_[0] = '\0';
      return;
    }
    if (in_block) {
      if (strcmp(raw_line, "END_VISTA_CONFIG_BACKUP") == 0) {
        in_block = false;
        applyRestoreJson(io, block_json_, true);
        block_json_[0] = '\0';
      } else {
        size_t cur = strlen(block_json_);
        size_t add = strlen(raw_line);
        if (cur + add + 1 < sizeof(block_json_)) {
          memcpy(block_json_ + cur, raw_line, add + 1);
        }
      }
      return;
    }

    if (strcasecmp(raw_line, "HELP") == 0 || strcmp(raw_line, "?") == 0) {
      io.println(
          "Commands: HELP | STATUS | WIFI_DIAG | BACKUP | CONFIG EXPORT | "
          "RESTORE <json> | CONFIG IMPORT <json> | CONFIG RESET | "
          "KEYPAD <keys> | PANEL_REBOOT | REBOOT");
      return;
    }

    if (strcasecmp(raw_line, "STATUS") == 0) {
      printStatusJson(io);
      return;
    }

    if (strncasecmp(raw_line, "SET_INV_RX ", 11) == 0) {
      cfg_->invert_rx = (atoi(raw_line + 11) != 0);
      store_->save(*cfg_);
      hw_->reconfigure(*cfg_);
      io.printf("{\"ok\":true,\"invert_rx\":%s}\n",
                cfg_->invert_rx ? "true" : "false");
      return;
    }

    if (strcasecmp(raw_line, "WIFI_DIAG") == 0) {
      printWifiDiagJson(io);
      return;
    }

    if (strcasecmp(raw_line, "BACKUP") == 0 ||
        strcasecmp(raw_line, "CONFIG EXPORT") == 0 ||
        strcasecmp(raw_line, "CONFIG BACKUP") == 0) {
      char json[1536];
      serializeConfigBackup(*cfg_, net_ ? net_->staMac() : "", millis(), json,
                            sizeof(json), false);
      io.println("BEGIN_VISTA_CONFIG_BACKUP");
      io.println(json);
      io.println("END_VISTA_CONFIG_BACKUP");
      return;
    }

    if (strncasecmp(raw_line, "RESTORE ", 8) == 0) {
      applyRestoreJson(io, raw_line + 8, true);
      return;
    }
    if (strncasecmp(raw_line, "CONFIG IMPORT ", 14) == 0) {
      applyRestoreJson(io, raw_line + 14, true);
      return;
    }
    if (strncasecmp(raw_line, "CONFIG RESTORE ", 15) == 0) {
      applyRestoreJson(io, raw_line + 15, true);
      return;
    }

    if (strcasecmp(raw_line, "CONFIG RESET") == 0) {
      bool saved = store_->factoryReset(*cfg_);
      applyLiveConfig(false);
      char crc_hex[9];
      formatCrc32Hex(computeConfigCrc32(*cfg_), crc_hex);
      io.printf("{\"ok\":%s,\"action\":\"config_reset\",\"crc32\":\"%s\"}\n",
                saved ? "true" : "false", crc_hex);
      return;
    }

    if (strncasecmp(raw_line, "KEYPAD ", 7) == 0) {
      const char* keys = raw_line + 7;
      bool ok = engine_ && engine_->queueKeys(keys, millis());
      io.printf("{\"ok\":%s,\"action\":\"keypad\",\"keys\":\"%s\"}\n",
                ok ? "true" : "false", keys);
      return;
    }

    if (strcasecmp(raw_line, "PANEL_REBOOT") == 0) {
      if (hw_) hw_->triggerPanelReboot(cfg_->reboot_pulse_ms, false);
      io.println("{\"ok\":true,\"action\":\"panel_reboot\"}");
      return;
    }

    if (strcasecmp(raw_line, "REBOOT") == 0 ||
        strcasecmp(raw_line, "RESTART") == 0 ||
        strcasecmp(raw_line, "REBOOT_MCU") == 0) {
      io.println("{\"ok\":true,\"action\":\"reboot_mcu\"}");
      io.flush();
      delay(100);
      ESP.restart();
      return;
    }

    io.printf("{\"ok\":false,\"error\":\"unknown_command\",\"cmd\":\"%s\"}\n",
              raw_line);
  }

  void applyRestoreJson(Stream& io, const char* json_str, bool strict_crc) {
    while (*json_str == ' ' || *json_str == '\t') ++json_str;
    char err[64] = "";
    BridgeConfig updated = *cfg_;
    if (!deserializeConfigBackup(json_str, strlen(json_str), updated, err,
                                 sizeof(err), strict_crc)) {
      io.printf("{\"ok\":false,\"action\":\"config_restore\",\"error\":\"%s\"}\n",
                err);
      return;
    }

    bool wifi_changed = (strcmp(cfg_->wifi_ssid, updated.wifi_ssid) != 0) ||
                        (strcmp(cfg_->wifi_password, updated.wifi_password) != 0) ||
                        (strcmp(cfg_->hostname, updated.hostname) != 0);
    *cfg_ = updated;
    bool nvs_ok = store_->save(*cfg_);
    applyLiveConfig(wifi_changed);

    char crc_hex[9];
    formatCrc32Hex(computeConfigCrc32(*cfg_), crc_hex);
    io.printf(
        "{\"ok\":%s,\"action\":\"config_restore\",\"nvs_saved\":%s,"
        "\"crc32\":\"%s\",\"hostname\":\"%s\",\"wifi_ssid\":\"%s\","
        "\"keypad_addr\":%u,\"mqtt_enabled\":%s}\n",
        nvs_ok ? "true" : "false", nvs_ok ? "true" : "false", crc_hex,
        cfg_->hostname, cfg_->wifi_ssid,
        static_cast<unsigned>(cfg_->keypad_addr),
        cfg_->mqtt_enabled ? "true" : "false");
  }

  void applyLiveConfig(bool reconnect_wifi) {
    if (led_) {
      led_->setOrderGrb(cfg_->led_order_grb);
    }
    if (hw_) {
      hw_->reconfigure(*cfg_);
    }
    if (mqtt_) {
      mqtt_->reconfigure(*cfg_);
    }
    if (reconnect_wifi && net_) {
      net_->reconnectStation(*cfg_);
    }
  }

  void printStatusJson(Stream& io) {
    uint32_t now_ms = millis();
    JsonDocument doc;
    doc["ok"] = true;
    doc["uptime_ms"] = now_ms;
    doc["free_heap"] = ESP.getFreeHeap();
    doc["sta_mac"] = net_ ? net_->staMac() : "";
    doc["ap_mac"] = net_ ? net_->apMac() : "";
    doc["ip"] = net_ ? net_->currentIp() : "0.0.0.0";
    doc["ap_active"] = net_ ? net_->isApActive() : false;
    doc["sta_connected"] = net_ ? net_->isStaConnected() : false;
    doc["hostname"] = cfg_->hostname;
    doc["wifi_ssid"] = cfg_->wifi_ssid;
    doc["keypad_addr"] = cfg_->keypad_addr;
    doc["led_state"] =
        engine_ ? EcpEngine::ledStateString(engine_->computeLedState(now_ms))
                : "flashing_blue";
    doc["ecp_synced"] = engine_ ? engine_->state().ecp_synced : false;
    doc["panel_state"] =
        engine_ ? EcpEngine::alarmStateString(engine_->state()) : "disarmed";
    char crc_hex[9];
    formatCrc32Hex(computeConfigCrc32(*cfg_), crc_hex);
    doc["config_crc32"] = crc_hex;

    String out;
    serializeJson(doc, out);
    io.println(out);
  }

  BridgeConfig* cfg_ = nullptr;
  ConfigStore* store_ = nullptr;

  void printWifiDiagJson(Stream& io) {
    wifi_mode_t mode = WIFI_MODE_NULL;
    esp_wifi_get_mode(&mode);
    wifi_config_t ap_cfg = {};
    esp_wifi_get_config(WIFI_IF_AP, &ap_cfg);
    uint8_t proto = 0;
    esp_wifi_get_protocol(WIFI_IF_AP, &proto);
    wifi_bandwidth_t bw = WIFI_BW_HT20;
    esp_wifi_get_bandwidth(WIFI_IF_AP, &bw);
    int8_t tx_pwr = 0;
    esp_wifi_get_max_tx_power(&tx_pwr);
    uint8_t ch = 0;
    wifi_second_chan_t sch = WIFI_SECOND_CHAN_NONE;
    esp_wifi_get_channel(&ch, &sch);

    wifi_mode_t prev_mode = mode;
    if (prev_mode == WIFI_MODE_AP) {
      WiFi.mode(WIFI_AP_STA);
      delay(50);
    }
    int n = WiFi.scanNetworks(false, true);

    JsonDocument doc;
    doc["wifi_mode"] = static_cast<int>(prev_mode);
    doc["ap_ssid"] = reinterpret_cast<const char*>(ap_cfg.ap.ssid);
    doc["ap_ssid_len"] = ap_cfg.ap.ssid_len;
    doc["ap_channel_cfg"] = ap_cfg.ap.channel;
    doc["rf_primary_channel"] = ch;
    doc["ap_hidden"] = ap_cfg.ap.ssid_hidden;
    doc["ap_authmode"] = static_cast<int>(ap_cfg.ap.authmode);
    doc["ap_beacon_ms"] = ap_cfg.ap.beacon_interval;
    doc["ap_dtim_period"] = ap_cfg.ap.dtim_period;
    doc["ap_csa_count"] = ap_cfg.ap.csa_count;
    doc["ap_cfg_err"] = net_ ? net_->lastApCfgErr() : 0;
    doc["ap_probe_reqs"] = net_ ? net_->probeReqCount() : 0;
    doc["ap_last_probe_rssi"] = net_ ? net_->lastProbeRssi() : 0;
    doc["ap_proto_bitmap"] = proto;
    doc["ap_bw"] = (bw == WIFI_BW_HT20) ? "HT20" : "HT40";
    doc["tx_power_dbm"] = tx_pwr * 0.25f;
    doc["ap_ip"] = WiFi.softAPIP().toString();
    doc["ap_clients"] = WiFi.softAPgetStationNum();
    doc["scan_2g_count"] = n;
    JsonArray top = doc["nearby_2g"].to<JsonArray>();
    for (int i = 0; i < n && i < 5; ++i) {
      JsonObject o = top.add<JsonObject>();
      o["ssid"] = WiFi.SSID(i);
      o["rssi"] = WiFi.RSSI(i);
      o["ch"] = WiFi.channel(i);
    }
    WiFi.scanDelete();
    if (prev_mode == WIFI_MODE_AP && cfg_ && cfg_->wifi_ssid[0] == '\0') {
      WiFi.mode(WIFI_AP);
    }

    String out;
    serializeJson(doc, out);
    io.println(out);
  }
  EcpEngine* engine_ = nullptr;
  EcpHardware* hw_ = nullptr;
  NetworkManager* net_ = nullptr;
  MqttBus* mqtt_ = nullptr;
  StatusLed* led_ = nullptr;

  Stream* alt_stream_ = nullptr;
  bool alt_is_hwcdc_ = false;
#if SOC_USB_SERIAL_JTAG_SUPPORTED && !(ARDUINO_USB_MODE && ARDUINO_USB_CDC_ON_BOOT)
  HWCDC aux_usb_cdc_;
#endif

  char line_primary_[kLineCap] = {0};
  size_t len_primary_ = 0;
  bool in_block_primary_ = false;

  char line_alt_[kLineCap] = {0};
  size_t len_alt_ = 0;
  bool in_block_alt_ = false;

  char block_json_[kLineCap] = {0};
};

}  // namespace vista
