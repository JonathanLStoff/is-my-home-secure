#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>

#include "config_store.h"
#include "ecp_hardware.h"
#include "ecp_protocol.h"
#include "mqtt_bus.h"
#include "network_mgr.h"
#include "status_led.h"
#include "web_ui.h"

namespace vista {

class BridgeWebServer {
 public:
  BridgeWebServer() : server_(8080) {}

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

    static const char* kHeaderKeys[] = {"X-API-Password", "X-OTA-Password", "Authorization"};
    server_.collectHeaders(kHeaderKeys, 3);

    server_.on("/", HTTP_GET, [this]() { handleRoot(); });
    server_.on("/wiring", HTTP_GET, [this]() { handleRoot(); });
    server_.on("/api/status", HTTP_GET, [this]() { handleStatus(); });
    server_.on("/api/command", HTTP_POST, [this]() { handleCommand(); });
    server_.on("/api/reboot", HTTP_POST, [this]() { handleReboot(); });
    server_.on("/api/selftest", HTTP_POST, [this]() { handleSelfTest(); });
    server_.on("/api/bus-timing", HTTP_GET, [this]() { handleBusTiming(); });
    server_.on("/api/history", HTTP_GET, [this]() { handleHistory(); });
    server_.on("/api/history/clear", HTTP_POST, [this]() {
      if (!checkOptionalAuth()) return;
      hw_->lock();
      engine_->history().clear();
      hw_->unlock();
      server_.send(200, "application/json", "{\"ok\":true}");
    });
    server_.on("/api/function-dump", HTTP_GET,
               [this]() { handleFunctionDump(); });
    server_.on("/api/wifi/scan", HTTP_GET, [this]() { handleWifiScan(); });
    server_.on("/api/config/wifi", HTTP_POST, [this]() { handleSaveWifi(); });
    server_.on("/api/config/hardware", HTTP_POST,
               [this]() { handleSaveHardware(); });
    server_.on("/api/config/mqtt", HTTP_POST, [this]() { handleSaveMqtt(); });
    server_.on("/api/config/auth", HTTP_POST, [this]() { handleSaveAuth(); });
    server_.on("/api/config/backup", HTTP_GET,
               [this]() { handleConfigBackup(); });
    server_.on(
        "/api/config/restore", HTTP_POST,
        [this]() { handleConfigRestoreComplete(); },
        [this]() { handleConfigRestoreUpload(); });
    server_.on(
        "/api/ota", HTTP_POST,
        [this]() { handleOtaComplete(); },
        [this]() { handleOtaUpload(); });
    server_.on("/api/config/reset", HTTP_POST,
               [this]() { handleConfigReset(); });

    // Captive portal helper routes on port 8080
    server_.onNotFound([this]() {
      server_.sendHeader("Location", "/", true);
      server_.send(302, "text/plain", "Redirecting to /");
    });

    server_.begin();
    Serial.println("[HTTP] Web UI & API server listening on port 8080");
  }

  void poll() {
    server_.handleClient();
    if (pending_mcu_restart_ &&
        static_cast<int32_t>(millis() - mcu_restart_at_ms_) >= 0) {
      pending_mcu_restart_ = false;
      ESP.restart();
    }
  }

 private:
  // Local browser UI requires no password; HA integration supplies X-API-Password or ?auth=1
  bool checkOptionalAuth() {
    bool auth_requested = (server_.arg("auth") == "1") ||
                          server_.hasHeader("X-API-Password") ||
                          server_.hasHeader("Authorization");
    if (!auth_requested) return true;
    if (cfg_->api_password[0] == '\0') return true;

    String supplied = server_.header("X-API-Password");
    if (supplied.length() == 0 && server_.hasHeader("Authorization")) {
      String auth = server_.header("Authorization");
      if (auth.startsWith("Bearer ")) {
        supplied = auth.substring(7);
      } else {
        supplied = auth;
      }
    }
    if (supplied.length() == 0 && server_.hasArg("password")) {
      supplied = server_.arg("password");
    }

    if (supplied == cfg_->api_password) {
      return true;
    }
    server_.send(401, "application/json",
                 "{\"ok\":false,\"error\":\"invalid_api_password\"}");
    return false;
  }

  void handleRoot() { server_.send_P(200, "text/html", kWebUiHtml); }

  void handleStatus() {
    if (!checkOptionalAuth()) return;

    JsonDocument doc;
    hw_->lock();
    uint32_t now_ms = millis();
    const PanelState& st = engine_->state();
    LedState led_st = engine_->computeLedState(now_ms);

    doc["ok"] = true;
    doc["uptime_ms"] = now_ms;
    doc["free_heap"] = ESP.getFreeHeap();
    doc["led_state"] = EcpEngine::ledStateString(led_st);
    doc["rebooting"] = hw_->isRebooting();
    doc["reboot_remaining_ms"] = hw_->rebootRemainingMs(now_ms);

    JsonObject net = doc["network"].to<JsonObject>();
    net["hostname"] = cfg_->hostname[0] ? cfg_->hostname : "adthack";
    net["mdns"] = String("http://") +
                  (cfg_->hostname[0] ? cfg_->hostname : "adthack") +
                  ".local:8080";
    net["ip"] = net_->currentIp();
    net["sta_mac"] = net_->staMac();
    net["ap_mac"] = net_->apMac();
    net["sta_connected"] = net_->isStaConnected();
    net["ap_active"] = net_->isApActive();
    net["rssi"] = net_->isStaConnected() ? WiFi.RSSI() : 0;

    JsonObject panel = doc["panel"].to<JsonObject>();
    panel["state"] = EcpEngine::alarmStateString(st);
    panel["ecp_synced"] = st.ecp_synced;
    panel["ready"] = st.ready;
    panel["disarmed"] = st.disarmed;
    panel["armed_away"] = st.armed_away;
    panel["armed_home"] = st.armed_stay || st.armed_instant;
    panel["armed_stay"] = st.armed_stay;
    panel["armed_night"] = st.armed_night;
    panel["armed_instant"] = st.armed_instant;
    panel["triggered"] = st.triggered;
    panel["fire_alarm"] = st.fire_alarm;
    panel["chime"] = st.chime;
    panel["ac_power"] = st.ac_power;
    panel["low_battery"] = st.low_battery;
    panel["check_trouble"] = st.check_trouble;
    panel["trouble"] = st.check_trouble || !st.ac_power || st.low_battery;
    panel["bypass"] = st.bypass_active;
    panel["in_programming"] = st.in_programming;
    panel["line1"] = st.line1;
    panel["line2"] = st.line2;
    panel["active_keypad_mask"] = st.active_keypad_mask;
    JsonArray obs_addrs = panel["observed_ecp_addresses"].to<JsonArray>();
    for (uint8_t addr = 16; addr <= 23; ++addr) {
      if (st.active_keypad_mask & (1UL << addr)) obs_addrs.add(addr);
    }
    if (st.lrr_detected) obs_addrs.add(28);
    if (st.aui_detected) obs_addrs.add(1);
    panel["aui_detected"] = st.aui_detected;
    panel["lrr_detected"] = st.lrr_detected;
    panel["rf_expander_detected"] = st.rf_expander_detected;
    panel["captured_installer_code"] = st.captured_installer_code;
    panel["rx_frames"] = st.rx_frames_ok;
    panel["tx_frames"] = st.tx_frames_sent;
    panel["mon_frames"] = st.mon_frames_ok;
    panel["checksum_errors"] = st.checksum_errors;
    panel["framing_errors"] = st.framing_errors;
    panel["parity_errors"] = st.parity_errors;
    panel["collisions"] = st.collisions;
    panel["reboot_count"] = st.reboot_count;
    panel["diag_rx_level"] = hw_->diagRxLevel();
    panel["diag_mon_level"] = hw_->diagMonLevel();
    panel["diag_edges_5s"] = hw_->diagEdges5s();
    panel["diag_min_pulse_us"] = hw_->diagMinPulseUs();
    panel["diag_mon_edges_5s"] = hw_->diagMonEdges5s();
    panel["diag_last_err_byte"] = hw_->diagLastErrByte();
    panel["diag_err_byte_count"] = hw_->diagErrByteCount();

    JsonArray zones = doc["zones"].to<JsonArray>();
    for (size_t i = 1; i <= kMaxZones; ++i) {
      const ZoneInfo& z = engine_->zone(i);
      if (!z.seen) continue;
      JsonObject zo = zones.add<JsonObject>();
      zo["zone"] = z.zone;
      zo["open"] = z.open;
      zo["state"] = z.open ? "open" : "closed";
      zo["bypass"] = z.bypass;
      zo["check"] = z.check;
      zo["alarm"] = z.alarm;
      zo["fault_count"] = z.fault_count;
      zo["updated_ms"] = z.last_change_ms;
    }

    JsonObject mq = doc["mqtt"].to<JsonObject>();
    mq["enabled"] = cfg_->mqtt_enabled;
    mq["connected"] = mqtt_->isConnected();
    mq["host"] = cfg_->mqtt_host;
    mq["port"] = cfg_->mqtt_port;
    mq["user"] = cfg_->mqtt_user;
    mq["prefix"] = cfg_->mqtt_prefix;

    JsonObject st_obj = doc["selftest"].to<JsonObject>();
    const WiringSelfTestResult& st_res = hw_->selfTestResult();
    st_obj["completed"] = st_res.completed;
    st_obj["all_ok"] = st_res.all_ok;
    st_obj["timestamp_ms"] = st_res.timestamp_ms;
    st_obj["rx_ok"] = st_res.rx_ok;
    st_obj["rx_detail"] = st_res.rx_detail;
    st_obj["mon_ok"] = st_res.mon_ok;
    st_obj["mon_idle_level"] = st_res.mon_idle_level;
    st_obj["mon_detail"] = st_res.mon_detail;
    st_obj["tx_loopback_ok"] = st_res.tx_loopback_ok;
    st_obj["tx_detail"] = st_res.tx_detail;
    st_obj["ecp_sync_ok"] = st_res.ecp_sync_ok;
    st_obj["summary"] = st_res.summary;

    JsonObject cf = doc["config"].to<JsonObject>();
    cf["wifi_ssid"] = cfg_->wifi_ssid;
    cf["keypad_addr"] = cfg_->keypad_addr;
    cf["rx_pin"] = cfg_->rx_pin;
    cf["tx_pin"] = cfg_->tx_pin;
    cf["monitor_pin"] = cfg_->monitor_pin;
    cf["led_pin"] = cfg_->led_pin;
    cf["reboot_pin"] = cfg_->reboot_pin;
    cf["reboot_pulse_ms"] = cfg_->reboot_pulse_ms;
    cf["invert_rx"] = cfg_->invert_rx;
    cf["invert_tx"] = cfg_->invert_tx;
    cf["invert_mon"] = cfg_->invert_mon;
    cf["ap_ssid"] = cfg_->ap_ssid;
    char crc_hex[9];
    formatCrc32Hex(computeConfigCrc32(*cfg_), crc_hex);
    cf["crc32"] = crc_hex;

    String out;
    serializeJson(doc, out);
    hw_->unlock();
    server_.send(200, "application/json", out);
  }

  void handleCommand() {
    if (!checkOptionalAuth()) return;

    JsonDocument doc;
    if (deserializeJson(doc, server_.arg("plain")) !=
        DeserializationError::Ok) {
      server_.send(400, "application/json",
                   "{\"ok\":false,\"error\":\"invalid_json\"}");
      return;
    }

    const char* action = doc["action"] | "";
    const char* code = doc["code"] | "";
    const char* keys = doc["keys"] | "";
    const char* inst_code = doc["installer_code"] | "";
    uint8_t zone = doc["zone"] | 0;
    uint8_t slot = doc["slot"] | 0;
    uint32_t now_ms = millis();
    bool ok = false;
    String msg;

    hw_->lock();
    if (strcmp(action, "arm_away") == 0) {
      ok = engine_->armAway(code, now_ms);
      msg = "Queued Arm Away command";
    } else if (strcmp(action, "arm_stay") == 0 ||
               strcmp(action, "arm_home") == 0) {
      ok = engine_->armStay(code, now_ms);
      msg = "Queued Arm Stay/Home command";
    } else if (strcmp(action, "arm_night") == 0) {
      ok = engine_->armNight(code, now_ms);
      msg = "Queued Arm Night command";
    } else if (strcmp(action, "arm_instant") == 0) {
      ok = engine_->armInstant(code, now_ms);
      msg = "Queued Arm Instant command";
    } else if (strcmp(action, "arm_max") == 0) {
      ok = engine_->armMax(code, now_ms);
      msg = "Queued Arm Maximum command";
    } else if (strcmp(action, "disarm") == 0) {
      ok = engine_->disarm(code, now_ms);
      msg = ok ? "Queued Disarm command" : "4-digit PIN required to disarm";
    } else if (strcmp(action, "toggle_chime") == 0) {
      ok = engine_->toggleChime(code, now_ms);
      msg = ok ? "Queued Chime toggle" : "4-digit PIN required for chime";
    } else if (strcmp(action, "bypass_zone") == 0) {
      ok = engine_->bypassZone(code, zone, now_ms);
      msg = ok ? (String("Queued Bypass for Zone ") + zone)
               : "4-digit PIN and zone (1..64) required";
    } else if (strcmp(action, "keypad") == 0) {
      ok = engine_->queueKeys(keys, now_ms);
      msg = String("Queued keys: ") + keys;
    } else if (strcmp(action, "installer_chord") == 0) {
      ok = engine_->sendInstallerChord(now_ms);
      msg = "Queued simultaneous *+# (0x0C) installer chord";
    } else if (strcmp(action, "read_installer_code") == 0) {
      ok = engine_->requestInstallerCodeReadback(now_ms);
      msg = "Queued #20 installer code readback (watching F7 LCD digits)";
    } else if (strcmp(action, "set_installer_code") == 0) {
      ok = engine_->setInstallerCode(code, now_ms);
      msg = ok ? "Queued *20 installer code update"
               : "Valid 4-digit PIN required";
    } else if (strcmp(action, "set_master_code") == 0) {
      ok = engine_->setMasterCode(inst_code, code, now_ms);
      msg = ok ? "Queued Master Code (slot 02) update"
               : "4-digit Installer PIN and new Master PIN required";
    } else if (strcmp(action, "set_user_code") == 0) {
      const char* new_code = doc["new_code"] | "";
      ok = engine_->setUserCode(code, slot, new_code, now_ms);
      msg = ok ? (String("Queued user code update for slot ") + slot)
               : "4-digit Master PIN, slot (3..33), and 4-digit new_code required";
    } else if (strcmp(action, "delete_user_code") == 0) {
      ok = engine_->deleteUserCode(code, slot, now_ms);
      msg = ok ? (String("Queued delete for user slot ") + slot)
               : "4-digit Master PIN and slot (3..33) required";
    } else if (strcmp(action, "reset_passcodes_1234") == 0) {
      ok = engine_->disarmAndResetPasscodes1234(code, now_ms);
      msg = ok ? "Queued Disarm + Installer (*20) & Master (02) reset to 1234"
               : "Enter current 4-digit Installer PIN (or enter programming first)";
    } else if (strcmp(action, "disable_dialer") == 0) {
      ok = engine_->disableDialerCallout(now_ms);
      msg = "Queued *41* *42* *290 dialer & communicator disablement";
    } else if (strcmp(action, "enable_kp17") == 0) {
      ok = engine_->enableVirtualKeypad17(now_ms);
      msg = "Queued *190 1 0 (enable keypad address 17)";
    } else if (strcmp(action, "exit_programming") == 0) {
      ok = engine_->exitInstallerProgramming(now_ms);
      msg = "Queued *99 safe programming exit";
    } else {
      hw_->unlock();
      server_.send(400, "application/json",
                   "{\"ok\":false,\"error\":\"unknown_action\"}");
      return;
    }

    size_t pending = engine_->pendingKeyCount();
    hw_->unlock();

    JsonDocument resp;
    resp["ok"] = ok;
    resp["message"] = msg;
    resp["pending_keys"] = pending;
    String out;
    serializeJson(resp, out);
    server_.send(ok ? 200 : 400, "application/json", out);
  }

  void handleReboot() {
    if (!checkOptionalAuth()) return;

    JsonDocument doc;
    deserializeJson(doc, server_.arg("plain"));
    bool installer_entry = doc["installer_entry"] | false;
    uint32_t duration_ms = doc["duration_ms"] | cfg_->reboot_pulse_ms;

    hw_->triggerPanelReboot(duration_ms, installer_entry);

    JsonDocument resp;
    resp["ok"] = true;
    resp["installer_entry"] = installer_entry;
    resp["duration_ms"] = duration_ms;
    resp["message"] =
        installer_entry
            ? "Panel power-cycle started; will inject *+# chord on bus sync"
            : "Panel power-cycle relay pulsed";
    String out;
    serializeJson(resp, out);
    server_.send(200, "application/json", out);
  }

  void handleSelfTest() {
    if (!checkOptionalAuth()) return;
    hw_->lock();
    const WiringSelfTestResult& st_res = hw_->runWiringSelfTest(millis());
    JsonDocument resp;
    resp["ok"] = true;
    resp["completed"] = st_res.completed;
    resp["all_ok"] = st_res.all_ok;
    resp["timestamp_ms"] = st_res.timestamp_ms;
    resp["rx_ok"] = st_res.rx_ok;
    resp["rx_detail"] = st_res.rx_detail;
    resp["mon_ok"] = st_res.mon_ok;
    resp["mon_idle_level"] = st_res.mon_idle_level;
    resp["mon_detail"] = st_res.mon_detail;
    resp["tx_loopback_ok"] = st_res.tx_loopback_ok;
    resp["tx_detail"] = st_res.tx_detail;
    resp["ecp_sync_ok"] = st_res.ecp_sync_ok;
    resp["summary"] = st_res.summary;
    hw_->unlock();
    String out;
    serializeJson(resp, out);
    server_.send(200, "application/json", out);
  }

  void handleBusTiming() {
    if (!checkOptionalAuth()) return;
    EcpHardware::RxPulse pulses[48];
    size_t n = hw_->copyRecentRxPulses(pulses, 48);
    JsonDocument resp;
    resp["ok"] = true;
    JsonArray arr = resp["pulses"].to<JsonArray>();
    for (size_t i = 0; i < n; ++i) {
      JsonObject o = arr.add<JsonObject>();
      o["lvl"] = pulses[i].level;
      o["us"] = pulses[i].dur_us;
    }
    String out;
    serializeJson(resp, out);
    server_.send(200, "application/json", out);
  }

  void handleHistory() {
    if (!checkOptionalAuth()) return;

    String fmt = server_.arg("format");
    bool download = (server_.arg("download") == "1");
    String limit_arg = server_.arg("limit");

    hw_->lock();
    const SignalHistoryRing& ring = engine_->history();
    size_t total = ring.size();
    size_t cap = ring.capacity();
    size_t mem_bytes = ring.memoryBytes();
    hw_->unlock();

    size_t max_items = total;
    if (!download && limit_arg != "all") {
      size_t parsed = limit_arg.length() > 0 ? static_cast<size_t>(limit_arg.toInt()) : 150;
      if (parsed == 0) parsed = 150;
      if (parsed < max_items) max_items = parsed;
    }
    size_t start_idx = total - max_items;

    if (fmt == "txt") {
      if (download) {
        server_.sendHeader("Content-Disposition",
                           "attachment; filename=\"adthack-ecp-history.txt\"",
                           true);
      }
      server_.setContentLength(CONTENT_LENGTH_UNKNOWN);
      server_.send(200, "text/plain; charset=utf-8", "");

      char line[320];
      snprintf(line, sizeof(line),
               "# VISTA-20P ECP Signal History (MAC %s, %u/%u entries, %u bytes buffer)\n",
               net_->staMac(), static_cast<unsigned>(total),
               static_cast<unsigned>(cap), static_cast<unsigned>(mem_bytes));
      server_.sendContent(line);

      String batch;
      batch.reserve(2048);
      for (size_t i = start_idx; i < total; ++i) {
        HistoryRecord r{};
        hw_->lock();
        if (i < ring.size()) r = ring.at(i);
        hw_->unlock();

        char hex[kMaxRawFrameBytes * 3 + 4];
        formatHex(r.raw, r.raw_len, hex, sizeof(hex));
        snprintf(line, sizeof(line), "[%08lu ms] #%lu %-3s %-10s | %s | %s\n",
                 static_cast<unsigned long>(r.timestamp_ms),
                 static_cast<unsigned long>(r.seq),
                 EcpEngine::sourceString(r.source), r.tag, r.summary, hex);
        batch += line;
        if (batch.length() >= 1536) {
          server_.sendContent(batch);
          batch = "";
        }
      }
      if (batch.length() > 0) server_.sendContent(batch);
      return;
    }

    if (download) {
      server_.sendHeader("Content-Disposition",
                         "attachment; filename=\"adthack-ecp-history.json\"",
                         true);
    }
    server_.setContentLength(CONTENT_LENGTH_UNKNOWN);
    server_.send(200, "application/json", "");

    char hdr[256];
    snprintf(hdr, sizeof(hdr),
             "{\"ok\":true,\"sta_mac\":\"%s\",\"count\":%u,\"capacity\":%u,"
             "\"buffer_bytes\":%u,\"max_cap_bytes\":1048576,\"entries\":[",
             net_->staMac(), static_cast<unsigned>(total),
             static_cast<unsigned>(cap), static_cast<unsigned>(mem_bytes));
    server_.sendContent(hdr);

    String batch;
    batch.reserve(2048);
    for (size_t i = start_idx; i < total; ++i) {
      HistoryRecord r{};
      hw_->lock();
      if (i < ring.size()) r = ring.at(i);
      hw_->unlock();

      char hex[kMaxRawFrameBytes * 3 + 4];
      formatHex(r.raw, r.raw_len, hex, sizeof(hex));

      JsonDocument item;
      item["seq"] = r.seq;
      item["ts"] = r.timestamp_ms;
      item["source"] = EcpEngine::sourceString(r.source);
      item["pkt"] = r.packet_type;
      item["tag"] = r.tag;
      item["summary"] = r.summary;
      item["hex"] = hex;

      String one;
      serializeJson(item, one);
      if (i > start_idx) batch += ",";
      batch += one;
      if (batch.length() >= 1536) {
        server_.sendContent(batch);
        batch = "";
      }
    }
    batch += "]}";
    server_.sendContent(batch);
  }

  void buildFunctionDumpDoc(JsonDocument& doc) {
    const PanelState& st = engine_->state();

    doc["report_type"] = "vista20p_adt_ecp_function_dump";
    doc["firmware_version"] = "1.0.0-esp32c6";
    doc["uptime_ms"] = millis();

    JsonObject hw = doc["device_identity"].to<JsonObject>();
    hw["mcu"] = "ESP32-C6 (RISC-V Wi-Fi 6)";
    hw["hostname"] = cfg_->hostname[0] ? cfg_->hostname : "adthack";
    hw["sta_mac"] = net_->staMac();
    hw["ap_mac"] = net_->apMac();
    hw["ip"] = net_->currentIp();
    hw["virtual_keypad_addr"] = cfg_->keypad_addr;
    hw["pins"]["ecp_rx"] = cfg_->rx_pin;
    hw["pins"]["ecp_tx"] = cfg_->tx_pin;
    hw["pins"]["ecp_monitor"] = cfg_->monitor_pin;
    hw["pins"]["ws2812_led"] = cfg_->led_pin;
    hw["pins"]["panel_reboot_relay"] = cfg_->reboot_pin;

    JsonObject arm = doc["arm_disarm_capabilities"].to<JsonObject>();
    arm["current_state"] = EcpEngine::alarmStateString(st);
    arm["ready_to_arm"] = st.ready;
    arm["lcd_line1"] = st.line1;
    arm["lcd_line2"] = st.line2;
    arm["commands"]["arm_away"] = "[4-digit PIN] + 2 (or Quick Arm #2)";
    arm["commands"]["arm_stay"] = "[4-digit PIN] + 3 (or Quick Arm #3)";
    arm["commands"]["arm_night"] = "[4-digit PIN] + 33";
    arm["commands"]["arm_instant"] = "[4-digit PIN] + 7";
    arm["commands"]["arm_maximum"] = "[4-digit PIN] + 4";
    arm["commands"]["disarm"] = "[4-digit PIN] + 1";
    arm["commands"]["toggle_chime"] = "[4-digit PIN] + 9";
    arm["commands"]["bypass_zone"] = "[4-digit PIN] + 6 + [2-digit Zone]";

    JsonArray zarr = doc["zone_telemetry"].to<JsonArray>();
    for (size_t i = 1; i <= kMaxZones; ++i) {
      const ZoneInfo& z = engine_->zone(i);
      if (!z.seen) continue;
      JsonObject zo = zarr.add<JsonObject>();
      zo["zone"] = z.zone;
      zo["type"] = (z.zone <= 8) ? "vista_hardwired_loop" : "ecp_expander_or_rf";
      zo["state"] = z.open ? "OPEN" : "CLOSED";
      zo["bypass"] = z.bypass;
      zo["check_trouble"] = z.check;
      zo["alarm"] = z.alarm;
      zo["fault_count"] = z.fault_count;
      zo["last_change_ms"] = z.last_change_ms;
    }

    JsonObject dialer = doc["dialer_lockout_and_callout"].to<JsonObject>();
    dialer["dialer_disable_macro_sent"] = st.dialer_disabled_inferred;
    dialer["in_programming_mode"] = st.in_programming;
    dialer["clear_primary_phone"] = "*41*";
    dialer["clear_secondary_phone"] = "*42*";
    dialer["disable_ip_gsm_lrr_communicator"] = "*29 0";
    dialer["power_up_installer_recovery"] =
        "Pulse GPIO6 reboot relay -> inject simultaneous *+# (0x0C) within 50s -> enters field 20 unless exited via *98";
    dialer["safe_exit_command"] = "*99 (never *98)";

    JsonObject pass = doc["passcode_management"].to<JsonObject>();
    pass["captured_installer_code"] = st.captured_installer_code;
    pass["common_defaults"]["adt_vista"] = "6321";
    pass["common_defaults"]["honeywell_factory"] = "4112";
    pass["common_defaults"]["adt_command_7_touchscreen"] = "1111 / 2222 / 1234";
    pass["read_installer_code_seq"] = "#20 (reads 4 two-digit frames on F7 LCD)";
    pass["set_installer_code_seq"] = "*20 + [4-digit PIN]";
    pass["set_master_code_from_installer"] = "[Installer PIN] + 8 + 02 + [New 4-digit Master PIN]";
    pass["set_user_code_seq"] = "[Master PIN] + 8 + [User 03..33] + [4-digit PIN]";
    pass["delete_user_code_seq"] = "[Master PIN] + 8 + [User 03..33] + # + 0";

    JsonObject meta = doc["peripheral_and_command7_inferences"].to<JsonObject>();
    meta["target_panel_board"] = "Honeywell/Ademco VISTA-20P (SAVS20P5 / WA3000-9.12)";
    meta["active_keypad_bitmask_hex"] = String("0x") + String(st.active_keypad_mask, HEX);
    JsonArray addrs = meta["observed_ecp_addresses"].to<JsonArray>();
    for (uint8_t a = 0; a < 32; ++a) {
      if (st.active_keypad_mask & (1UL << a)) {
        addrs.add(a);
      }
    }
    meta["aui_touchscreen_detected"] = st.aui_detected;
    meta["lrr_cellguard_detected"] = st.lrr_detected;
    meta["rf_or_zone_expander_detected"] = st.rf_expander_detected;
    meta["ac_power_present"] = st.ac_power;
    meta["backup_battery_low"] = st.low_battery;
    meta["adt_command_7_relationship"] =
        "VISTA-20P brain supplies 12V-13.8V AUX DC bus power and terminates legacy wired contact loops "
        "bridged into the ADT Command 7\" (Qolsys-based) panel via wired-to-wireless takeover/ECP bus.";
  }

  void handleFunctionDump() {
    if (!checkOptionalAuth()) return;

    String fmt = server_.arg("format");
    bool download = (server_.arg("download") == "1");

    JsonDocument doc;
    hw_->lock();
    buildFunctionDumpDoc(doc);
    String captured_pin = engine_->state().captured_installer_code[0]
                              ? String(engine_->state().captured_installer_code)
                              : String("None");
    String alarm_str = EcpEngine::alarmStateString(engine_->state());
    hw_->unlock();

    if (fmt == "html") {
      if (download) {
        server_.sendHeader(
            "Content-Disposition",
            "attachment; filename=\"adthack-function-dump.html\"", true);
      }
      String jsonPretty;
      serializeJsonPretty(doc, jsonPretty);

      String html;
      html.reserve(jsonPretty.length() + 1400);
      html += "<!DOCTYPE html><html><head><meta charset='utf-8'>"
              "<title>VISTA-20P & ADT Function Dump Report</title>"
              "<style>body{font-family:system-ui,monospace;background:#0d1117;color:#e6edf3;padding:24px;max-width:1040px;margin:auto}"
              "h1,h2{color:#79c0ff}pre{background:#161b22;border:1px solid #30363d;padding:16px;border-radius:8px;overflow:auto}"
              ".box{background:#161b22;border:1px solid #30363d;padding:14px;border-radius:8px;margin-bottom:16px}</style></head><body>";
      html += "<h1>VISTA-20P &amp; ADT Panel Capability / Function Dump</h1>";
      html += "<div class='box'><b>ESP32-C6 STA MAC:</b> " +
              String(net_->staMac()) + " &bull; <b>Hostname:</b> " +
              String(cfg_->hostname) + " &bull; <b>State:</b> " +
              alarm_str +
              " &bull; <b>Captured #20 PIN:</b> " +
              captured_pin +
              "</div>";
      html += "<h2>Full Structured Capability Dump (JSON)</h2><pre>";
      html += jsonPretty;
      html += "</pre></body></html>";
      server_.send(200, "text/html; charset=utf-8", html);
      return;
    }

    if (download) {
      server_.sendHeader("Content-Disposition",
                         "attachment; filename=\"adthack-function-dump.json\"",
                         true);
    }
    String out;
    serializeJsonPretty(doc, out);
    server_.send(200, "application/json", out);
  }

  void handleWifiScan() {
    wifi_mode_t prev_mode = WiFi.getMode();
    if (prev_mode == WIFI_AP) {
      WiFi.mode(WIFI_AP_STA);
      delay(50);
    }
    int n = WiFi.scanNetworks(false, false);
    JsonDocument doc;
    JsonArray arr = doc["networks"].to<JsonArray>();
    for (int i = 0; i < n; ++i) {
      JsonObject o = arr.add<JsonObject>();
      o["ssid"] = WiFi.SSID(i);
      o["rssi"] = WiFi.RSSI(i);
      o["open"] = (WiFi.encryptionType(i) == WIFI_AUTH_OPEN);
    }
    WiFi.scanDelete();
    if (prev_mode == WIFI_AP && cfg_->wifi_ssid[0] == '\0') {
      WiFi.mode(WIFI_AP);
    }
    String out;
    serializeJson(doc, out);
    server_.send(200, "application/json", out);
  }

  void handleSaveWifi() {
    if (!checkOptionalAuth()) return;
    JsonDocument doc;
    if (deserializeJson(doc, server_.arg("plain")) !=
        DeserializationError::Ok) {
      server_.send(400, "application/json", "{\"ok\":false}");
      return;
    }
    const char* ssid = doc["ssid"] | "";
    const char* pass = doc["password"] | "";
    const char* host = doc["hostname"] | "adthack";

    copyConfigStr(cfg_->wifi_ssid, sizeof(cfg_->wifi_ssid), ssid);
    copyConfigStr(cfg_->wifi_password, sizeof(cfg_->wifi_password), pass);
    copyConfigStr(cfg_->hostname, sizeof(cfg_->hostname), host);
    store_->save(*cfg_);

    server_.send(200, "application/json",
                 "{\"ok\":true,\"message\":\"Saved Wi-Fi credentials to NVS; connecting...\"}");
    delay(100);
    net_->reconnectStation(*cfg_);
  }

  void handleSaveHardware() {
    if (!checkOptionalAuth()) return;
    JsonDocument doc;
    if (deserializeJson(doc, server_.arg("plain")) !=
        DeserializationError::Ok) {
      server_.send(400, "application/json", "{\"ok\":false}");
      return;
    }
    uint8_t kp = doc["keypad_addr"] | cfg_->keypad_addr;
    if (kp >= 16 && kp <= 23) cfg_->keypad_addr = kp;
    cfg_->reboot_pulse_ms = doc["reboot_pulse_ms"] | cfg_->reboot_pulse_ms;
    cfg_->invert_rx = doc["invert_rx"] | cfg_->invert_rx;
    cfg_->invert_tx = doc["invert_tx"] | cfg_->invert_tx;
    cfg_->invert_mon = doc["invert_mon"] | cfg_->invert_mon;
    store_->save(*cfg_);
    hw_->reconfigure(*cfg_);

    server_.send(200, "application/json",
                 "{\"ok\":true,\"message\":\"Hardware ECP configuration updated\"}");
  }

  void handleSaveMqtt() {
    if (!checkOptionalAuth()) return;
    JsonDocument doc;
    if (deserializeJson(doc, server_.arg("plain")) !=
        DeserializationError::Ok) {
      server_.send(400, "application/json", "{\"ok\":false}");
      return;
    }
    cfg_->mqtt_enabled = doc["enabled"] | false;
    const char* host = doc["host"] | "";
    copyConfigStr(cfg_->mqtt_host, sizeof(cfg_->mqtt_host), host);
    cfg_->mqtt_port = doc["port"] | 1883;
    const char* user = doc["user"] | "";
    copyConfigStr(cfg_->mqtt_user, sizeof(cfg_->mqtt_user), user);
    if (doc["password"].is<const char*>()) {
      const char* pw = doc["password"];
      if (pw[0] != '\0') {
        copyConfigStr(cfg_->mqtt_password, sizeof(cfg_->mqtt_password), pw);
      }
    }
    const char* pfx = doc["prefix"] | "adthack";
    copyConfigStr(cfg_->mqtt_prefix, sizeof(cfg_->mqtt_prefix), pfx);
    store_->save(*cfg_);
    mqtt_->reconfigure(*cfg_);

    server_.send(200, "application/json",
                 "{\"ok\":true,\"message\":\"MQTT configuration saved\"}");
  }

  void handleSaveAuth() {
    if (!checkOptionalAuth()) return;
    JsonDocument doc;
    if (deserializeJson(doc, server_.arg("plain")) !=
        DeserializationError::Ok) {
      server_.send(400, "application/json", "{\"ok\":false}");
      return;
    }
    if (doc["api_password"].is<const char*>()) {
      const char* pw = doc["api_password"] | "";
      copyConfigStr(cfg_->api_password, sizeof(cfg_->api_password), pw);
    }
    if (doc["ota_password"].is<const char*>()) {
      const char* opw = doc["ota_password"] | "";
      if (opw[0] != '\0') {
        copyConfigStr(cfg_->ota_password, sizeof(cfg_->ota_password), opw);
      }
    }
    store_->save(*cfg_);
    server_.send(200, "application/json",
                 "{\"ok\":true,\"message\":\"API / OTA passwords saved\"}");
  }

  bool isOtaAuthorized() {
    const char* expected = (cfg_->ota_password[0] != '\0')
                               ? cfg_->ota_password
                               : "12345678FUCKU";
    String supplied = server_.header("X-OTA-Password");
    if (supplied.length() == 0 && server_.hasHeader("Authorization")) {
      String auth = server_.header("Authorization");
      supplied = auth.startsWith("Bearer ") ? auth.substring(7) : auth;
    }
    if (supplied.length() == 0 && server_.hasArg("password")) {
      supplied = server_.arg("password");
    }
    return supplied == expected;
  }

  void handleOtaUpload() {
    HTTPUpload& up = server_.upload();
    if (up.status == UPLOAD_FILE_START) {
      ota_ok_ = false;
      ota_err_ = "";
      if (!isOtaAuthorized()) {
        ota_err_ = "unauthorized_ota_password";
        return;
      }
      Serial.printf("[OTA] Starting Wi-Fi firmware upload: %s\n",
                    up.filename.c_str());
      if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
        ota_err_ = Update.errorString();
      } else {
        ota_ok_ = true;
      }
    } else if (up.status == UPLOAD_FILE_WRITE) {
      if (ota_ok_) {
        if (Update.write(up.buf, up.currentSize) != up.currentSize) {
          ota_ok_ = false;
          ota_err_ = Update.errorString();
        }
      }
    } else if (up.status == UPLOAD_FILE_END) {
      if (ota_ok_) {
        if (!Update.end(true)) {
          ota_ok_ = false;
          ota_err_ = Update.errorString();
        } else {
          Serial.printf("[OTA] Upload complete (%u bytes); rebooting...\n",
                        static_cast<unsigned>(up.totalSize));
        }
      }
    } else if (up.status == UPLOAD_FILE_ABORTED) {
      if (ota_ok_) {
        Update.abort();
      }
      ota_ok_ = false;
      ota_err_ = "upload_aborted";
    }
  }

  void handleOtaComplete() {
    if (!isOtaAuthorized()) {
      server_.send(401, "application/json",
                   "{\"ok\":false,\"error\":\"invalid_ota_password\"}");
      return;
    }
    if (!ota_ok_) {
      JsonDocument doc;
      doc["ok"] = false;
      doc["error"] = ota_err_.length() ? ota_err_ : "ota_failed";
      String out;
      serializeJson(doc, out);
      server_.send(500, "application/json", out);
      return;
    }
    server_.send(200, "application/json",
                 "{\"ok\":true,\"message\":\"Wi-Fi OTA update applied; rebooting ESP32-C6...\"}");
    pending_mcu_restart_ = true;
    mcu_restart_at_ms_ = millis() + 450;
  }

  void handleConfigBackup() {
    if (!checkOptionalAuth()) return;
    bool download = (server_.arg("download") == "1");
    if (download) {
      server_.sendHeader("Content-Disposition",
                         "attachment; filename=\"adthack-config-backup.json\"",
                         true);
    }
    char buf[1600];
    serializeConfigBackup(*cfg_, net_ ? net_->staMac() : "", millis(), buf,
                          sizeof(buf), true);
    server_.send(200, "application/json", buf);
  }

  void handleConfigRestoreUpload() {
    HTTPUpload& up = server_.upload();
    if (up.status == UPLOAD_FILE_START) {
      upload_buf_ = "";
      upload_overflow_ = false;
      upload_buf_.reserve(1600);
    } else if (up.status == UPLOAD_FILE_WRITE) {
      if (upload_buf_.length() + up.currentSize <= 4096) {
        upload_buf_.concat(reinterpret_cast<const char*>(up.buf),
                           up.currentSize);
      } else {
        upload_overflow_ = true;
      }
    }
  }

  void handleConfigRestoreComplete() {
    if (!checkOptionalAuth()) return;
    if (upload_overflow_) {
      upload_buf_ = "";
      upload_overflow_ = false;
      server_.send(413, "application/json",
                   "{\"ok\":false,\"error\":\"backup_file_too_large\"}");
      return;
    }

    String payload =
        (upload_buf_.length() > 0) ? upload_buf_ : server_.arg("plain");
    upload_buf_ = "";

    char err[64] = "";
    BridgeConfig updated = *cfg_;
    bool strict_crc = (server_.arg("strict_crc") != "0");
    if (!deserializeConfigBackup(payload.c_str(), payload.length(), updated,
                                 err, sizeof(err), strict_crc)) {
      JsonDocument eresp;
      eresp["ok"] = false;
      eresp["error"] = err;
      String out;
      serializeJson(eresp, out);
      server_.send(400, "application/json", out);
      return;
    }

    bool wifi_changed =
        (strcmp(cfg_->wifi_ssid, updated.wifi_ssid) != 0) ||
        (strcmp(cfg_->wifi_password, updated.wifi_password) != 0) ||
        (strcmp(cfg_->hostname, updated.hostname) != 0);

    *cfg_ = updated;
    bool saved = store_->save(*cfg_);
    if (led_) led_->setOrderGrb(cfg_->led_order_grb);
    if (hw_) hw_->reconfigure(*cfg_);
    if (mqtt_) mqtt_->reconfigure(*cfg_);

    bool reboot_mcu = (server_.arg("reboot") == "1");
    char crc_hex[9];
    formatCrc32Hex(computeConfigCrc32(*cfg_), crc_hex);

    JsonDocument resp;
    resp["ok"] = saved;
    resp["nvs_saved"] = saved;
    resp["crc32"] = crc_hex;
    resp["hostname"] = cfg_->hostname;
    resp["wifi_ssid"] = cfg_->wifi_ssid;
    resp["keypad_addr"] = cfg_->keypad_addr;
    resp["rebooting_mcu"] = reboot_mcu;
    resp["message"] = reboot_mcu
                          ? "Configuration restored to NVS; restarting ESP32..."
                          : "Configuration restored to NVS and applied live";
    String out;
    serializeJson(resp, out);
    server_.send(saved ? 200 : 500, "application/json", out);

    if (reboot_mcu) {
      pending_mcu_restart_ = true;
      mcu_restart_at_ms_ = millis() + 400;
    } else if (wifi_changed && net_) {
      delay(80);
      net_->reconnectStation(*cfg_);
    }
  }

  void handleConfigReset() {
    if (!checkOptionalAuth()) return;
    bool saved = store_->factoryReset(*cfg_);
    if (led_) led_->setOrderGrb(cfg_->led_order_grb);
    if (hw_) hw_->reconfigure(*cfg_);
    if (mqtt_) mqtt_->reconfigure(*cfg_);
    char crc_hex[9];
    formatCrc32Hex(computeConfigCrc32(*cfg_), crc_hex);
    JsonDocument resp;
    resp["ok"] = saved;
    resp["crc32"] = crc_hex;
    resp["message"] = "Factory configuration defaults restored to NVS";
    String out;
    serializeJson(resp, out);
    server_.send(saved ? 200 : 500, "application/json", out);
  }

  static void formatHex(const uint8_t* raw, size_t len, char* out,
                        size_t out_size) {
    if (!out || out_size == 0) return;
    size_t pos = 0;
    for (size_t i = 0; i < len && (pos + 4) < out_size; ++i) {
      pos += snprintf(out + pos, out_size - pos, "%s%02X", (i > 0 ? " " : ""),
                      raw[i]);
    }
    out[pos] = '\0';
  }

  WebServer server_;
  BridgeConfig* cfg_ = nullptr;
  ConfigStore* store_ = nullptr;
  EcpEngine* engine_ = nullptr;
  EcpHardware* hw_ = nullptr;
  NetworkManager* net_ = nullptr;
  MqttBus* mqtt_ = nullptr;
  StatusLed* led_ = nullptr;
  String upload_buf_;
  bool upload_overflow_ = false;
  bool ota_ok_ = false;
  String ota_err_;
  bool pending_mcu_restart_ = false;
  uint32_t mcu_restart_at_ms_ = 0;
};

}  // namespace vista
