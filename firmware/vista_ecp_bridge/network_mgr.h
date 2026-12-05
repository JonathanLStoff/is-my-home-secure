#pragma once

#include <Arduino.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>
#include "esp_mac.h"
#include "esp_wifi.h"
#include "mdns.h"
#include "config_store.h"

namespace vista {

class NetworkManager {
 public:
  NetworkManager() : redirect_server_(80) {}

  void begin(const BridgeConfig& cfg) {
    cfg_ = cfg;
    readHardwareMacs();

    WiFi.persistent(false);
    WiFi.setAutoReconnect(true);
    WiFi.setSleep(false);

    // Explicitly set DHCP hostname BEFORE WiFi.mode / WiFi.begin so routers show "adthack"
    const char* host = (cfg_.hostname[0] != '\0') ? cfg_.hostname : "adthack";
    WiFi.setHostname(host);
    if (cfg_.wifi_ssid[0] != '\0') {
      Serial.printf("[NET] Connecting to Wi-Fi SSID \"%s\" as DHCP hostname \"%s\" (MAC %s)...\n",
                    cfg_.wifi_ssid, host, sta_mac_);
      WiFi.mode(WIFI_STA);
      WiFi.setHostname(host);
      WiFi.begin(cfg_.wifi_ssid, cfg_.wifi_password);

      uint32_t start_ms = millis();
      while (WiFi.status() != WL_CONNECTED && (millis() - start_ms) < 15000) {
        delay(200);
      }
    }

    if (WiFi.status() == WL_CONNECTED) {
      sta_connected_ = true;
      ap_active_ = false;
      WiFi.setSleep(false);
      esp_wifi_set_ps(WIFI_PS_NONE);
      WiFi.setTxPower(WIFI_POWER_15dBm);
      Serial.printf("[NET] Connected! IP=%s Hostname=%s MAC=%s RSSI=%d dBm\n",
                    WiFi.localIP().toString().c_str(), WiFi.getHostname(),
                    sta_mac_, WiFi.RSSI());
      startMdns();
    } else {
      startFallbackAp();
    }

    startPort80Redirect();
  }

  void reconnectStation(const BridgeConfig& cfg) {
    cfg_ = cfg;
    const char* host = (cfg_.hostname[0] != '\0') ? cfg_.hostname : "adthack";
    if (cfg_.wifi_ssid[0] == '\0') {
      startFallbackAp();
      return;
    }

    Serial.printf("[NET] Reconfiguring STA -> SSID \"%s\" (hostname \"%s\")\n",
                  cfg_.wifi_ssid, host);
    WiFi.disconnect(false, true);
    delay(40);
    WiFi.mode(ap_active_ ? WIFI_AP_STA : WIFI_STA);
    WiFi.setHostname(host);
    WiFi.begin(cfg_.wifi_ssid, cfg_.wifi_password);
    last_sta_retry_ms_ = millis();
  }

  void poll(uint32_t now_ms) {
    if (ap_active_) {
      dns_server_.processNextRequest();
      uint8_t clients = WiFi.softAPgetStationNum();
      if (clients != last_ap_clients_) {
        if (clients > last_ap_clients_ && WiFi.AP.netif() != nullptr) {
          // Announce adthack.local over mDNS immediately when a phone/laptop joins adt-hack
          mdns_netif_action(
              WiFi.AP.netif(),
              static_cast<mdns_event_actions_t>(MDNS_EVENT_ENABLE_IP4 |
                                                MDNS_EVENT_ANNOUNCE_IP4));
        }
        last_ap_clients_ = clients;
      }
    }
    redirect_server_.handleClient();
    bool now_connected = (WiFi.status() == WL_CONNECTED);
    if (now_connected && !sta_connected_) {
      sta_connected_ = true;
      Serial.printf("[NET] Wi-Fi STA connected: IP=%s Hostname=%s\n",
                    WiFi.localIP().toString().c_str(), WiFi.getHostname());
      startMdns();
      // Keep AP up for 20s after interactive setup so browser receives HTTP response cleanly,
      // then shut down open AP once stably on home Wi-Fi.
      ap_shutdown_at_ms_ = ap_active_ ? (now_ms + 20000) : 0;
    } else if (!now_connected && sta_connected_) {
      sta_connected_ = false;
      Serial.println("[NET] Wi-Fi STA lost connection; enabling fallback AP adt-hack");
      startFallbackAp();
    }

    if (ap_active_ && sta_connected_ && ap_shutdown_at_ms_ > 0 &&
        static_cast<int32_t>(now_ms - ap_shutdown_at_ms_) >= 0) {
      Serial.println("[NET] Station stable; disabling temporary provisioning AP");
      dns_server_.stop();
      WiFi.softAPdisconnect(true);
      WiFi.mode(WIFI_STA);
      ap_active_ = false;
      ap_shutdown_at_ms_ = 0;
    }

    // Periodically retry saved STA while running on fallback AP
    if (ap_active_ && !sta_connected_ && cfg_.wifi_ssid[0] != '\0' &&
        (now_ms - last_sta_retry_ms_) > 30000) {
      last_sta_retry_ms_ = now_ms;
      WiFi.setHostname(cfg_.hostname[0] ? cfg_.hostname : "adthack");
      WiFi.begin(cfg_.wifi_ssid, cfg_.wifi_password);
    }
  }

  const char* staMac() const { return sta_mac_; }
  const char* apMac() const { return ap_mac_; }
  bool isStaConnected() const { return sta_connected_; }
  bool isApActive() const { return ap_active_; }

  String currentIp() const {
    if (sta_connected_) return WiFi.localIP().toString();
    if (ap_active_) return WiFi.softAPIP().toString();
    return "0.0.0.0";
  }

  uint32_t probeReqCount() const { return probe_req_count_; }
  int lastProbeRssi() const { return last_probe_rssi_; }
  int lastApCfgErr() const { return static_cast<int>(last_ap_cfg_err_); }

 private:
  void readHardwareMacs() {
    uint8_t m[6] = {0};
    if (esp_read_mac(m, ESP_MAC_WIFI_STA) == ESP_OK) {
      snprintf(sta_mac_, sizeof(sta_mac_), "%02X:%02X:%02X:%02X:%02X:%02X",
               m[0], m[1], m[2], m[3], m[4], m[5]);
    }
    if (esp_read_mac(m, ESP_MAC_WIFI_SOFTAP) == ESP_OK) {
      snprintf(ap_mac_, sizeof(ap_mac_), "%02X:%02X:%02X:%02X:%02X:%02X",
               m[0], m[1], m[2], m[3], m[4], m[5]);
    }
  }

  void startFallbackAp() {
    const char* ap_name = (cfg_.ap_ssid[0] != '\0') ? cfg_.ap_ssid : "adt-hack";
    const char* host = (cfg_.hostname[0] != '\0') ? cfg_.hostname : "adthack";

    // Pure WIFI_AP when unconfigured so STA never steals channel/radio time
    bool has_sta = (cfg_.wifi_ssid[0] != '\0');
    WiFi.mode(has_sta ? WIFI_AP_STA : WIFI_AP);
    registerApProbeHandler();
    WiFi.setSleep(false);
    esp_wifi_set_ps(WIFI_PS_NONE);

    wifi_country_t country = {"US", 1, 11, 20, WIFI_COUNTRY_POLICY_MANUAL};
    esp_wifi_set_country(&country);

    // Configure 802.11b/g/n + 20MHz BEFORE softAP beacon template creation
    esp_wifi_set_protocol(
        WIFI_IF_AP,
        WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G | WIFI_PROTOCOL_11N);
    esp_wifi_set_bandwidth(WIFI_IF_AP, WIFI_BW_HT20);
    if (has_sta) {
      esp_wifi_set_protocol(
          WIFI_IF_STA,
          WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G | WIFI_PROTOCOL_11N);
      esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW_HT20);
    }

    WiFi.setHostname(host);
    WiFi.softAPsetHostname(host);

    IPAddress ap_ip(192, 168, 4, 1);
    IPAddress subnet(255, 255, 255, 0);
    WiFi.softAPConfig(ap_ip, ap_ip, subnet);

    bool ok = WiFi.softAP(ap_name, nullptr, 1, 0, 4, false);

    // Preserve driver defaults and set valid IEEE 802.11 DTIM=2 & CSA=3
    wifi_config_t ap_cfg = {};
    esp_wifi_get_config(WIFI_IF_AP, &ap_cfg);
    memset(ap_cfg.ap.ssid, 0, sizeof(ap_cfg.ap.ssid));
    strncpy(reinterpret_cast<char*>(ap_cfg.ap.ssid), ap_name,
            sizeof(ap_cfg.ap.ssid) - 1);
    ap_cfg.ap.ssid_len = static_cast<uint8_t>(strlen(ap_name));
    memset(ap_cfg.ap.password, 0, sizeof(ap_cfg.ap.password));
    ap_cfg.ap.channel = 1;
    ap_cfg.ap.authmode = WIFI_AUTH_OPEN;
    ap_cfg.ap.pairwise_cipher = WIFI_CIPHER_TYPE_NONE;
    ap_cfg.ap.ssid_hidden = 0;
    ap_cfg.ap.max_connection = 4;
    ap_cfg.ap.beacon_interval = 100;
    ap_cfg.ap.dtim_period = 2;
    ap_cfg.ap.csa_count = 3;
    ap_cfg.ap.ftm_responder = false;
    ap_cfg.ap.pmf_cfg.capable = false;
    ap_cfg.ap.pmf_cfg.required = false;
    last_ap_cfg_err_ = esp_wifi_set_config(WIFI_IF_AP, &ap_cfg);

    WiFi.setTxPower(WIFI_POWER_17dBm);
    delay(150);

    ap_ip = WiFi.softAPIP();
    dns_server_.stop();
    dns_server_.setErrorReplyCode(DNSReplyCode::NoError);
    dns_server_.setTTL(30);
    dns_server_.start(53, "*", ap_ip);
    ap_active_ = ok && (last_ap_cfg_err_ == ESP_OK);
    last_sta_retry_ms_ = millis();

    startMdns();

    Serial.printf(
        "[NET] Fallback Open AP \"%s\" (ch 1, dtim=2, cfg_err=%d) active at "
        "http://%s:8080 & http://%s.local (STA MAC=%s, AP MAC=%s)\n",
        ap_name, static_cast<int>(last_ap_cfg_err_),
        ap_ip.toString().c_str(), host, sta_mac_, ap_mac_);
  }

  void startMdns() {
    const char* host = (cfg_.hostname[0] != '\0') ? cfg_.hostname : "adthack";
    MDNS.end();
    if (MDNS.begin(host)) {
      MDNS.setInstanceName("VISTA-20P ECP Bridge (adthack)");
      MDNS.addService("http", "tcp", 8080);
      MDNS.addService("adthack", "tcp", 8080);
      MDNS.addServiceTxt("adthack", "tcp", "mac",
                         static_cast<const char*>(sta_mac_));
      MDNS.addServiceTxt("adthack", "tcp", "hostname", host);
      MDNS.addServiceTxt("adthack", "tcp", "board", "esp32c6");
      MDNS.addServiceTxt("adthack", "tcp", "api", "/api/status");

      // Explicitly enable & announce mDNS on SoftAP and STA netifs even if WIFI_EVENT fired earlier
      if (ap_active_ && WiFi.AP.netif() != nullptr) {
        mdns_register_netif(WiFi.AP.netif());
        mdns_netif_action(
            WiFi.AP.netif(),
            static_cast<mdns_event_actions_t>(MDNS_EVENT_ENABLE_IP4 |
                                              MDNS_EVENT_ANNOUNCE_IP4));
      }
      if (sta_connected_ && WiFi.STA.netif() != nullptr) {
        mdns_register_netif(WiFi.STA.netif());
        mdns_netif_action(
            WiFi.STA.netif(),
            static_cast<mdns_event_actions_t>(MDNS_EVENT_ENABLE_IP4 |
                                              MDNS_EVENT_ANNOUNCE_IP4));
      }
      Serial.printf("[NET] mDNS active: http://%s.local -> :8080\n", host);
    } else {
      Serial.println("[NET] WARNING: mDNS failed to start");
    }
  }

  void sendPort80Redirect() {
    String req_host = redirect_server_.hostHeader();
    int colon = req_host.indexOf(':');
    if (colon > 0) {
      req_host = req_host.substring(0, colon);
    }
    String lower_host = req_host;
    lower_host.toLowerCase();

    String my_host =
        String((cfg_.hostname[0] != '\0') ? cfg_.hostname : "adthack");
    my_host.toLowerCase();
    String ip_str = currentIp();

    // Preserve adthack.local / adthack / device IP; rewrite all OS captive-portal probe domains to raw IP
    bool is_own_host = (lower_host == (my_host + ".local")) ||
                       (lower_host == my_host) || (lower_host == ip_str) ||
                       (lower_host == "192.168.4.1");
    String target_host = is_own_host ? req_host : ip_str;
    String path = is_own_host ? redirect_server_.uri() : String("/");
    if (path.length() == 0 || path[0] != '/') path = "/";
    String target = "http://" + target_host + ":8080" + path;
    redirect_server_.sendHeader("Cache-Control", "no-store", true);
    redirect_server_.sendHeader("Location", target, true);
    redirect_server_.send(302, "text/plain", "Redirecting to " + target);
  }

  void startPort80Redirect() {
    redirect_server_.on("/", HTTP_ANY, [this]() { sendPort80Redirect(); });
    redirect_server_.onNotFound([this]() { sendPort80Redirect(); });
    redirect_server_.begin();
    Serial.println("[NET] Port 80 -> :8080 HTTP redirector started");
  }
  BridgeConfig cfg_;
  DNSServer dns_server_;
  WebServer redirect_server_;

  char sta_mac_[20] = "00:00:00:00:00:00";
  char ap_mac_[20] = "00:00:00:00:00:00";
  bool sta_connected_ = false;
  bool ap_active_ = false;
  uint32_t last_sta_retry_ms_ = 0;
  uint32_t ap_shutdown_at_ms_ = 0;
  uint8_t last_ap_clients_ = 0;
  void registerApProbeHandler() {
    if (probe_handler_registered_) return;
    probe_handler_registered_ = true;
    esp_event_handler_instance_register(
        WIFI_EVENT, WIFI_EVENT_AP_PROBEREQRECVED, &onProbeReqEvent, this,
        nullptr);
  }

  static void onProbeReqEvent(void* arg, esp_event_base_t /*base*/,
                              int32_t /*id*/, void* data) {
    auto* self = static_cast<NetworkManager*>(arg);
    if (!self) return;
    self->probe_req_count_++;
    if (data) {
      auto* ev = static_cast<wifi_event_ap_probe_req_rx_t*>(data);
      self->last_probe_rssi_ = ev->rssi;
    }
  }

  bool probe_handler_registered_ = false;
  volatile uint32_t probe_req_count_ = 0;
  volatile int last_probe_rssi_ = 0;
  esp_err_t last_ap_cfg_err_ = ESP_OK;
};

}  // namespace vista
