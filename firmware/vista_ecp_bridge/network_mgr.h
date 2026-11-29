#pragma once

#include <Arduino.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>
#include "esp_mac.h"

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
      Serial.printf("[NET] Connected! IP=%s Hostname=%s MAC=%s RSSI=%d dBm\n",
                    WiFi.localIP().toString().c_str(), WiFi.getHostname(),
                    sta_mac_, WiFi.RSSI());
    } else {
      startFallbackAp();
    }

    startMdns();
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
    WiFi.mode(ap_active_ ? WIFI_AP_STA : WIFI_STA);
    WiFi.setHostname(host);
    WiFi.begin(cfg_.wifi_ssid, cfg_.wifi_password);
    last_sta_retry_ms_ = millis();
  }

  void poll(uint32_t now_ms) {
    if (ap_active_) {
      dns_server_.processNextRequest();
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
    WiFi.mode((cfg_.wifi_ssid[0] != '\0') ? WIFI_AP_STA : WIFI_AP);
    WiFi.setHostname(host);
    // Open / unsecured provisioning AP per specification
    bool ok = WiFi.softAP(ap_name);
    delay(100);
    IPAddress ap_ip = WiFi.softAPIP();
    dns_server_.setErrorReplyCode(DNSReplyCode::NoError);
    dns_server_.start(53, "*", ap_ip);
    ap_active_ = ok;
    last_sta_retry_ms_ = millis();

    Serial.printf("[NET] Fallback Open AP \"%s\" active at http://%s:8080 (STA MAC=%s, AP MAC=%s)\n",
                  ap_name, ap_ip.toString().c_str(), sta_mac_, ap_mac_);
  }

  void startMdns() {
    const char* host = (cfg_.hostname[0] != '\0') ? cfg_.hostname : "adthack";
    MDNS.end();
    if (MDNS.begin(host)) {
      MDNS.setInstanceName("VISTA-20P ECP Bridge (adthack)");
      MDNS.addService("http", "tcp", 8080);
      MDNS.addService("adthack", "tcp", 8080);
      MDNS.addServiceTxt("adthack", "tcp", "mac", sta_mac_);
      MDNS.addServiceTxt("adthack", "tcp", "hostname", host);
      MDNS.addServiceTxt("adthack", "tcp", "board", "esp32c6");
      MDNS.addServiceTxt("adthack", "tcp", "api", "/api/status");
      Serial.printf("[NET] mDNS active: http://%s.local:8080\n", host);
    } else {
      Serial.println("[NET] WARNING: mDNS failed to start");
    }
  }

  void startPort80Redirect() {
    redirect_server_.onNotFound([this]() {
      String host = redirect_server_.hostHeader();
      int colon = host.indexOf(':');
      if (colon > 0) {
        host = host.substring(0, colon);
      }
      if (host.length() == 0 ||
          host.indexOf("captive") >= 0 ||
          host.indexOf("connectivitycheck") >= 0 ||
          host.indexOf("msftconnecttest") >= 0) {
        host = currentIp();
      }
      String target = "http://" + host + ":8080/";
      redirect_server_.sendHeader("Location", target, true);
      redirect_server_.send(302, "text/plain", "Redirecting to " + target);
    });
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
};

}  // namespace vista
