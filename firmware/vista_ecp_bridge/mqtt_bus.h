#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <WiFi.h>
#include "mqtt_client.h"

#include "config_store.h"
#include "ecp_hardware.h"
#include "ecp_protocol.h"

namespace vista {

class MqttBus {
 public:
  void begin(const BridgeConfig& cfg, EcpEngine* engine, EcpHardware* hw) {
    cfg_ = cfg;
    engine_ = engine;
    hw_ = hw;
    snprintf(lwt_topic_, sizeof(lwt_topic_), "%s/availability",
             prefix());
    if (cfg_.mqtt_enabled && cfg_.mqtt_host[0] != '\0' &&
        WiFi.status() == WL_CONNECTED) {
      startClient();
    }
  }

  void reconfigure(const BridgeConfig& cfg) {
    stopClient();
    cfg_ = cfg;
    snprintf(lwt_topic_, sizeof(lwt_topic_), "%s/availability",
             prefix());
    if (cfg_.mqtt_enabled && cfg_.mqtt_host[0] != '\0' &&
        WiFi.status() == WL_CONNECTED) {
      startClient();
    }
  }

  void poll(uint32_t now_ms) {
    if (!cfg_.mqtt_enabled || cfg_.mqtt_host[0] == '\0') return;
    if (WiFi.status() == WL_CONNECTED && client_ == nullptr) {
      startClient();
    }
    if (connected_ && (pending_full_sync_ || (now_ms - last_periodic_pub_ms_) > 30000)) {
      pending_full_sync_ = false;
      last_periodic_pub_ms_ = now_ms;
      publishSystemStatus();
      publishAllSeenZones();
    }
  }

  void onEngineEvent(const char* event_type, int zone_id) {
    if (!connected_ || !client_ || !engine_) return;

    publishSystemStatus();
    if (zone_id >= 1 && zone_id <= static_cast<int>(kMaxZones)) {
      publishZoneState(static_cast<size_t>(zone_id));
    }

    // Publish real-time non-retained event stream
    JsonDocument doc;
    doc["event"] = event_type;
    doc["uptime_ms"] = millis();
    doc["state"] = EcpEngine::alarmStateString(engine_->state());
    doc["line1"] = engine_->state().line1;
    doc["line2"] = engine_->state().line2;
    if (zone_id > 0) {
      const ZoneInfo& z = engine_->zone(static_cast<size_t>(zone_id));
      doc["zone"] = z.zone;
      doc["open"] = z.open;
      doc["bypass"] = z.bypass;
      doc["alarm"] = z.alarm;
      doc["check"] = z.check;
    }
    if (engine_->state().captured_installer_code[0] != '\0') {
      doc["installer_code"] = engine_->state().captured_installer_code;
    }
    char payload[384];
    size_t n = serializeJson(doc, payload, sizeof(payload));
    char topic[80];
    snprintf(topic, sizeof(topic), "%s/event", prefix());
    esp_mqtt_client_publish(client_, topic, payload, static_cast<int>(n), 0, 0);
  }

  bool isConnected() const { return connected_; }

 private:
  const char* prefix() const {
    return (cfg_.mqtt_prefix[0] != '\0') ? cfg_.mqtt_prefix : "adthack";
  }

  void startClient() {
    if (client_ != nullptr) return;

    esp_mqtt_client_config_t mcfg = {};
    mcfg.broker.address.hostname = cfg_.mqtt_host;
    mcfg.broker.address.port = cfg_.mqtt_port > 0 ? cfg_.mqtt_port : 1883;
    mcfg.broker.address.transport = MQTT_TRANSPORT_OVER_TCP;
    mcfg.credentials.client_id =
        cfg_.mqtt_client_id[0] ? cfg_.mqtt_client_id : "adthack-esp32c6";
    if (cfg_.mqtt_user[0] != '\0') {
      mcfg.credentials.username = cfg_.mqtt_user;
    }
    if (cfg_.mqtt_password[0] != '\0') {
      mcfg.credentials.authentication.password = cfg_.mqtt_password;
    }
    mcfg.session.last_will.topic = lwt_topic_;
    mcfg.session.last_will.msg = "offline";
    mcfg.session.last_will.msg_len = 7;
    mcfg.session.last_will.qos = 1;
    mcfg.session.last_will.retain = 1;
    mcfg.session.keepalive = 60;

    client_ = esp_mqtt_client_init(&mcfg);
    if (!client_) {
      Serial.println("[MQTT] Failed to initialize esp_mqtt_client");
      return;
    }
    esp_mqtt_client_register_event(client_, MQTT_EVENT_ANY, mqttEventThunk,
                                   this);
    esp_mqtt_client_start(client_);
    Serial.printf("[MQTT] Connecting to mqtt://%s:%u (prefix=%s)...\n",
                  cfg_.mqtt_host, cfg_.mqtt_port, prefix());
  }

  void stopClient() {
    connected_ = false;
    if (client_) {
      esp_mqtt_client_stop(client_);
      esp_mqtt_client_destroy(client_);
      client_ = nullptr;
    }
  }

  static void mqttEventThunk(void* handler_args, esp_event_base_t /*base*/,
                             int32_t event_id, void* event_data) {
    MqttBus* self = static_cast<MqttBus*>(handler_args);
    if (self) {
      self->handleMqttEvent(static_cast<esp_mqtt_event_id_t>(event_id),
                            static_cast<esp_mqtt_event_handle_t>(event_data));
    }
  }

  void handleMqttEvent(esp_mqtt_event_id_t id, esp_mqtt_event_handle_t ev) {
    switch (id) {
      case MQTT_EVENT_CONNECTED: {
        connected_ = true;
        Serial.println("[MQTT] Connected to broker!");
        esp_mqtt_client_publish(client_, lwt_topic_, "online", 6, 1, 1);

        char sub_topic[96];
        snprintf(sub_topic, sizeof(sub_topic), "%s/command/+", prefix());
        esp_mqtt_client_subscribe(client_, sub_topic, 1);
        pending_full_sync_ = true;
        break;
      }
      case MQTT_EVENT_DISCONNECTED:
        connected_ = false;
        Serial.println("[MQTT] Disconnected from broker");
        break;
      case MQTT_EVENT_DATA:
        if (ev && ev->topic && ev->topic_len > 0) {
          handleCommandMessage(ev->topic, ev->topic_len, ev->data,
                               ev->data_len);
        }
        break;
      default:
        break;
    }
  }

  void handleCommandMessage(const char* topic, int topic_len, const char* data,
                            int data_len) {
    if (!engine_) return;
    char tbuf[96];
    int tlen = topic_len < static_cast<int>(sizeof(tbuf) - 1)
                   ? topic_len
                   : static_cast<int>(sizeof(tbuf) - 1);
    memcpy(tbuf, topic, tlen);
    tbuf[tlen] = '\0';

    char dbuf[256];
    int dlen = data_len < static_cast<int>(sizeof(dbuf) - 1)
                   ? data_len
                   : static_cast<int>(sizeof(dbuf) - 1);
    if (data && dlen > 0) {
      memcpy(dbuf, data, dlen);
    } else {
      dlen = 0;
    }
    dbuf[dlen] = '\0';

    uint32_t now_ms = millis();
    const char* cmd = strrchr(tbuf, '/');
    if (!cmd) return;
    ++cmd;  // skip '/'

    JsonDocument doc;
    bool is_json = (deserializeJson(doc, dbuf) == DeserializationError::Ok) &&
                   doc.is<JsonObject>();

    if (strcmp(cmd, "arm") == 0) {
      const char* mode = is_json ? (doc["mode"] | "away") : dbuf;
      const char* code = is_json ? (doc["code"] | "") : "";
      if (strcasecmp(mode, "home") == 0 || strcasecmp(mode, "stay") == 0) {
        engine_->armStay(code, now_ms);
      } else if (strcasecmp(mode, "night") == 0) {
        engine_->armNight(code, now_ms);
      } else if (strcasecmp(mode, "instant") == 0) {
        engine_->armInstant(code, now_ms);
      } else {
        engine_->armAway(code, now_ms);
      }
    } else if (strcmp(cmd, "disarm") == 0) {
      const char* code = is_json ? (doc["code"] | "") : dbuf;
      engine_->disarm(code, now_ms);
    } else if (strcmp(cmd, "keypad") == 0) {
      const char* keys = is_json ? (doc["keys"] | "") : dbuf;
      engine_->queueKeys(keys, now_ms);
    } else if (strcmp(cmd, "reboot") == 0) {
      bool installer_entry = is_json ? (doc["installer_entry"] | false) : false;
      uint32_t dur = is_json ? (doc["duration_ms"] | cfg_.reboot_pulse_ms)
                             : cfg_.reboot_pulse_ms;
      if (hw_) {
        hw_->triggerPanelReboot(dur, installer_entry);
      }
    }
  }

  void publishSystemStatus() {
    if (!connected_ || !client_ || !engine_) return;
    const PanelState& st = engine_->state();

    JsonDocument doc;
    doc["state"] = EcpEngine::alarmStateString(st);
    doc["ecp_synced"] = st.ecp_synced;
    doc["ready"] = st.ready;
    doc["disarmed"] = st.disarmed;
    doc["armed_away"] = st.armed_away;
    doc["armed_home"] = st.armed_stay || st.armed_instant;
    doc["armed_night"] = st.armed_night;
    doc["triggered"] = st.triggered;
    doc["chime"] = st.chime;
    doc["ac_power"] = st.ac_power;
    doc["low_battery"] = st.low_battery;
    doc["trouble"] = st.check_trouble || !st.ac_power || st.low_battery;
    doc["check"] = st.check_trouble;
    doc["bypass"] = st.bypass_active;
    doc["in_programming"] = st.in_programming;
    doc["line1"] = st.line1;
    doc["line2"] = st.line2;
    doc["rx_frames"] = st.rx_frames_ok;
    doc["tx_frames"] = st.tx_frames_sent;

    char buf[512];
    size_t n = serializeJson(doc, buf, sizeof(buf));
    char topic[96];
    snprintf(topic, sizeof(topic), "%s/system/status", prefix());
    esp_mqtt_client_publish(client_, topic, buf, static_cast<int>(n), 0, 1);

    snprintf(topic, sizeof(topic), "%s/keypad/line1", prefix());
    esp_mqtt_client_publish(client_, topic, st.line1, strlen(st.line1), 0, 1);
    snprintf(topic, sizeof(topic), "%s/keypad/line2", prefix());
    esp_mqtt_client_publish(client_, topic, st.line2, strlen(st.line2), 0, 1);
  }

  void publishZoneState(size_t zone_1based) {
    if (!connected_ || !client_ || !engine_) return;
    const ZoneInfo& z = engine_->zone(zone_1based);
    if (!z.seen) return;

    JsonDocument doc;
    doc["zone"] = z.zone;
    doc["state"] = z.open ? "OPEN" : "CLOSED";
    doc["fault"] = z.open;
    doc["bypass"] = z.bypass;
    doc["alarm"] = z.alarm;
    doc["check"] = z.check;
    doc["fault_count"] = z.fault_count;
    doc["updated_ms"] = z.last_change_ms;

    char buf[256];
    size_t n = serializeJson(doc, buf, sizeof(buf));
    char topic[96];
    snprintf(topic, sizeof(topic), "%s/zone/%u/state", prefix(),
             static_cast<unsigned>(z.zone));
    esp_mqtt_client_publish(client_, topic, buf, static_cast<int>(n), 0, 1);
  }

  void publishAllSeenZones() {
    for (size_t i = 1; i <= kMaxZones; ++i) {
      if (engine_->zone(i).seen) {
        publishZoneState(i);
      }
    }
  }

  BridgeConfig cfg_;
  EcpEngine* engine_ = nullptr;
  EcpHardware* hw_ = nullptr;
  esp_mqtt_client_handle_t client_ = nullptr;
  char lwt_topic_[80] = "adthack/availability";
  bool connected_ = false;
  bool pending_full_sync_ = false;
  uint32_t last_periodic_pub_ms_ = 0;
};

}  // namespace vista
