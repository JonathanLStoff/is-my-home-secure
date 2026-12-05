/*
 * VISTA-20P & ADT Panel ECP Bus Bridge for ESP32-C6
 *
 * Target: ESP32-C6 Dual USB-C Development Board (esp32:esp32:esp32c6)
 * ECP Bus: 4800 baud, 8-E-2
 *   - GPIO 4  : ECP RX (VISTA Terminal 7 Yellow via 47k resistor)
 *   - GPIO 5  : ECP TX (VISTA Terminal 6 Green via 1k + 2N3904 NPN, inverted)
 *   - GPIO 10 : ECP Monitor (VISTA Terminal 6 Green via 47k resistor)
 *   - GPIO 8  : WS2812 RGB Status LED (Blue blink = Idle, 50% Green = Sync, Red blink = Error)
 *   - GPIO 6  : Panel Power-Cycle Relay Control (for 50s power-up *+# installer recovery)
 */

#include <Arduino.h>

#include "config_store.h"
#include "ecp_hardware.h"
#include "ecp_protocol.h"
#include "mqtt_bus.h"
#include "network_mgr.h"
#include "serial_cli.h"
#include "status_led.h"
#include "web_server.h"

namespace {

vista::BridgeConfig g_config;
vista::ConfigStore g_store;
vista::EcpEngine g_engine;
vista::EcpHardware g_ecp_hw;
vista::StatusLed g_led;
vista::NetworkManager g_net;
vista::MqttBus g_mqtt;
vista::BridgeWebServer g_web;
vista::SerialCli g_cli;

uint32_t g_last_heartbeat_ms = 0;

void onEngineStateEvent(const char* event_type, int zone_id, void* /*ctx*/) {
  g_mqtt.onEngineEvent(event_type, zone_id);
}

void ecpPollTask(void* /*arg*/) {
  for (;;) {
    uint32_t now_ms = millis();
    g_ecp_hw.lock();
    g_ecp_hw.poll(now_ms);
    vista::LedState led_state = g_engine.computeLedState(now_ms);
    g_ecp_hw.unlock();
    g_led.update(led_state, now_ms);
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(250);

  Serial.println();
  Serial.println("============================================================");
  Serial.println("  VISTA-20P & ADT Panel ECP Bridge (ESP32-C6 / adthack)");
  Serial.println("============================================================");

  if (!g_store.load(g_config)) {
    g_store.save(g_config);
  }

  // Initialize WS2812 status LED immediately (starts in Flashing Blue idle state)
  g_led.begin(g_config.led_pin, g_config.led_order_grb);
  g_led.update(vista::LedState::IDLE_FLASHING_BLUE, millis());

  // Initialize ECP engine + UART1 / GPIO10 monitor / GPIO6 power-cycle relay
  g_engine.setCallback(onEngineStateEvent, nullptr);
  g_ecp_hw.begin(g_config, &g_engine);

  // Bring up Wi-Fi STA (hostname "adthack") or fallback open AP ("adt-hack") + mDNS + :80 redirect
  g_net.begin(g_config);

  // Start MQTT client (if configured) and Web UI / REST API on port 8080
  g_mqtt.begin(g_config, &g_engine, &g_ecp_hw);
  g_web.begin(&g_config, &g_store, &g_engine, &g_ecp_hw, &g_net, &g_mqtt,
              &g_led);
  g_cli.begin(&g_config, &g_store, &g_engine, &g_ecp_hw, &g_net, &g_mqtt,
              &g_led);

  char crc_hex[9];
  vista::formatCrc32Hex(vista::computeConfigCrc32(g_config), crc_hex);
  char boot_line[220];
  snprintf(
      boot_line, sizeof(boot_line),
      "[BOOT] Ready! Web UI: http://%s.local:8080 (IP: %s, STA MAC: %s, CFG CRC32: %s, Heap: %lu B)",
      g_config.hostname, g_net.currentIp().c_str(), g_net.staMac(), crc_hex,
      static_cast<unsigned long>(ESP.getFreeHeap()));
  g_cli.printlnBoth(boot_line);

  xTaskCreate(ecpPollTask, "ecp_poll", 4096, nullptr, 2, nullptr);
}

void loop() {
  uint32_t now_ms = millis();

  g_net.poll(now_ms);
  g_web.poll();
  g_mqtt.poll(now_ms);
  g_cli.poll();

  if ((now_ms - g_last_heartbeat_ms) >= 10000) {
    g_last_heartbeat_ms = now_ms;
    g_ecp_hw.lock();
    vista::LedState led_state = g_engine.computeLedState(now_ms);
    bool synced = g_engine.state().ecp_synced;
    const char* alarm_st = vista::EcpEngine::alarmStateString(g_engine.state());
    uint32_t rx_ok = g_engine.state().rx_frames_ok;
    uint32_t tx_ok = g_engine.state().tx_frames_sent;
    uint32_t p_err = g_engine.state().parity_errors;
    uint32_t f_err = g_engine.state().framing_errors;
    g_ecp_hw.unlock();

    char hb[200];
    snprintf(
        hb, sizeof(hb),
        "[STATUS] up=%lus led=%s ecp_sync=%d state=%s rx=%lu tx=%lu ip=%s ap=%d heap=%lu",
        static_cast<unsigned long>(now_ms / 1000UL),
        vista::EcpEngine::ledStateString(led_state),
        synced ? 1 : 0, alarm_st,
        static_cast<unsigned long>(rx_ok),
        static_cast<unsigned long>(tx_ok),
        g_net.currentIp().c_str(), g_net.isApActive() ? 1 : 0,
        static_cast<unsigned long>(ESP.getFreeHeap()));
    g_cli.printlnBoth(hb);
    if (!synced) {
      char diag[200];
      snprintf(
          diag, sizeof(diag),
          "[ECP-DIAG] rx_lvl=%d mon_lvl=%d edges_5s=%lu min_pulse=%luus "
          "mon_edges=%lu inv_rx=%d parity_err=%lu frame_err=%lu err_byte=0x%02X",
          g_ecp_hw.diagRxLevel(), g_ecp_hw.diagMonLevel(),
          static_cast<unsigned long>(g_ecp_hw.diagEdges5s()),
          static_cast<unsigned long>(g_ecp_hw.diagMinPulseUs()),
          static_cast<unsigned long>(g_ecp_hw.diagMonEdges5s()),
          g_config.invert_rx ? 1 : 0,
          static_cast<unsigned long>(p_err),
          static_cast<unsigned long>(f_err),
          g_ecp_hw.diagLastErrByte());
      g_cli.printlnBoth(diag);
    }
  }

  delay(2);
}
