#pragma once

#include <Arduino.h>
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_timer.h"

#include "config_store.h"
#include "ecp_protocol.h"

namespace vista {

// Software 4800-baud 8-E-2 monitor edge buffer for GPIO 10 (Terminal 6 Green wire)
struct MonEdge {
  uint32_t timestamp_us;
  uint8_t level;
};

struct WiringSelfTestResult {
  bool completed = false;
  bool all_ok = false;
  uint32_t timestamp_ms = 0;
  bool rx_ok = false;
  String rx_detail;
  bool mon_ok = false;
  int mon_idle_level = 0;
  String mon_detail;
  bool tx_loopback_ok = false;
  String tx_detail;
  bool ecp_sync_ok = false;
  String summary;
};

class EcpHardware {
 public:
  void begin(const BridgeConfig& cfg, EcpEngine* engine) {
    cfg_ = cfg;
    engine_ = engine;
    if (!engine_mux_) {
      engine_mux_ = xSemaphoreCreateMutex();
    }
    engine_->setKeypadAddress(cfg_.keypad_addr);

    setupRebootPin();
    setupUart();
    setupMonitorIsr();
    setupRxDiagIsr();

    Serial.printf(
        "[ECP-HW] Initialized UART1 (4800 8E2) RX=GPIO%u(inv=%d) TX=GPIO%u(inv=%d) "
        "MON=GPIO%u REBOOT=GPIO%u KP_ADDR=%u\n",
        cfg_.rx_pin, cfg_.invert_rx ? 1 : 0, cfg_.tx_pin,
        cfg_.invert_tx ? 1 : 0, cfg_.monitor_pin, cfg_.reboot_pin,
        cfg_.keypad_addr);
  }

  void reconfigure(const BridgeConfig& cfg) {
    bool uart_changed = (cfg.rx_pin != cfg_.rx_pin) ||
                        (cfg.tx_pin != cfg_.tx_pin) ||
                        (cfg.invert_rx != cfg_.invert_rx) ||
                        (cfg.invert_tx != cfg_.invert_tx);
    cfg_ = cfg;
    if (engine_) {
      engine_->setKeypadAddress(cfg_.keypad_addr);
    }
    setupRebootPin();
    if (uart_changed) {
      uart_driver_delete(UART_NUM_1);
      setupUart();
    }
  }

  void poll(uint32_t now_ms) {
    processUartEvents(now_ms);
    processMonitorEdges(now_ms);
    processPollRequestPulse(now_ms);
    processRebootRelay(now_ms);
    if (engine_) {
      engine_->tick(now_ms);
    }
    if (!selftest_.completed && now_ms >= 3500) {
      runWiringSelfTest(now_ms);
    }
    printUnsyncedDiag(now_ms);
  }

  const WiringSelfTestResult& selfTestResult() const { return selftest_; }

  const WiringSelfTestResult& runWiringSelfTest(uint32_t now_ms) {
    WiringSelfTestResult res;
    res.completed = true;
    res.timestamp_ms = now_ms;

    uint32_t rx_frames = engine_ ? engine_->state().rx_frames_ok : 0;
    bool synced = engine_ ? engine_->state().ecp_synced : false;
    uint32_t rx_edges = rx_edge_count_ + last_diag_edges_;

    // 1. ECP RX (Yellow Term 7 -> 47k -> GPIO4)
    if (rx_frames > 0) {
      res.rx_ok = true;
      res.rx_detail = String("PASS (") + rx_frames + " valid RX frames)";
    } else if (rx_edges > 10) {
      res.rx_ok = false;
      res.rx_detail = String("FAIL: ") + rx_edges +
                      " edges on GPIO" + cfg_.rx_pin +
                      " but 0 valid frames (check invert_rx or Term 4 GND)";
    } else {
      res.rx_ok = false;
      res.rx_detail = String("FAIL: no ECP signal on GPIO") + cfg_.rx_pin +
                      " (check Yellow Term 7 -> 47k -> GPIO" + cfg_.rx_pin +
                      " & Term 4 GND)";
    }

    // 2. ECP Monitor (Green Term 6 -> 47k -> GPIO10)
    int raw_idle = gpio_get_level(static_cast<gpio_num_t>(cfg_.monitor_pin));
    int idle_lvl = cfg_.invert_mon ? (raw_idle ? 0 : 1) : (raw_idle ? 1 : 0);
    res.mon_idle_level = idle_lvl;
    uint32_t mon_edges = mon_edge_total_ + last_diag_mon_edges_;
    if (idle_lvl == 1) {
      res.mon_ok = true;
      res.mon_detail = String("PASS (Green idles HIGH, ") + mon_edges + " edges)";
    } else {
      res.mon_ok = false;
      res.mon_detail = String("FAIL: Green stuck LOW (0V) on GPIO") +
                       cfg_.monitor_pin +
                       " (check 2N3904 E/B/C short or Term 6 -> 47k -> GPIO" +
                       cfg_.monitor_pin + ")";
    }

    // 3. ECP TX / 2N3904 Loopback (GPIO5 -> 1k -> 2N3904 -> Term 6 <-> GPIO10)
    if (idle_lvl == 0) {
      res.tx_loopback_ok = false;
      res.tx_detail =
          "FAIL: Green bus already LOW before pulse (2N3904 shorted/swapped or GPIO10 open)";
    } else {
      gpio_num_t tx_g = static_cast<gpio_num_t>(cfg_.tx_pin);
      gpio_num_t mon_g = static_cast<gpio_num_t>(cfg_.monitor_pin);
      int active_lvl = cfg_.invert_tx ? 1 : 0;
      int inactive_lvl = cfg_.invert_tx ? 0 : 1;

      gpio_reset_pin(tx_g);
      gpio_set_direction(tx_g, GPIO_MODE_OUTPUT);
      gpio_set_level(tx_g, active_lvl);
      esp_rom_delay_us(180);
      int raw_pulled = gpio_get_level(mon_g);
      int pulled_lvl = cfg_.invert_mon ? (raw_pulled ? 0 : 1) : (raw_pulled ? 1 : 0);
      gpio_set_level(tx_g, inactive_lvl);

      uart_set_pin(UART_NUM_1, cfg_.tx_pin, cfg_.rx_pin, UART_PIN_NO_CHANGE,
                   UART_PIN_NO_CHANGE);
      uint32_t inv_mask = 0;
      if (cfg_.invert_rx) inv_mask |= UART_SIGNAL_RXD_INV;
      if (cfg_.invert_tx) inv_mask |= UART_SIGNAL_TXD_INV;
      uart_set_line_inverse(UART_NUM_1, inv_mask);

      if (pulled_lvl == 0) {
        res.tx_loopback_ok = true;
        res.tx_detail = String("PASS (GPIO") + cfg_.tx_pin +
                        " -> 2N3904 pulled Term 6 LOW cleanly)";
      } else {
        res.tx_loopback_ok = false;
        res.tx_detail = String("FAIL: GPIO") + cfg_.tx_pin +
                        " pulse did not pull Term 6 LOW (check 1k->Base, Emitter->GND, Collector->Term 6)";
      }
    }

    // 4. ECP Sync
    res.ecp_sync_ok = synced;
    res.all_ok = res.rx_ok && res.mon_ok && res.tx_loopback_ok && res.ecp_sync_ok;
    if (res.all_ok) {
      res.summary = "ALL WIRING CHECKS PASSED";
    } else if (!res.rx_ok) {
      res.summary = "RX WIRING FAULT (Yellow / GND)";
    } else if (!res.mon_ok || !res.tx_loopback_ok) {
      res.summary = "TX / 2N3904 / GREEN BUS FAULT";
    } else {
      res.summary = "WAITING FOR ECP SYNC";
    }

    selftest_ = res;
    Serial.printf("[SELFTEST] %s | RX=%d MON=%d TX=%d SYNC=%d\n",
                  res.summary.c_str(), res.rx_ok, res.mon_ok,
                  res.tx_loopback_ok, res.ecp_sync_ok);
    return selftest_;
  }

  void triggerPanelReboot(uint32_t duration_ms, bool auto_installer_chord) {
    uint32_t now_ms = millis();
    uint32_t pulse = (duration_ms >= 500 && duration_ms <= 30000)
                         ? duration_ms
                         : cfg_.reboot_pulse_ms;
    reboot_active_ = true;
    reboot_end_ms_ = now_ms + pulse;
    digitalWrite(cfg_.reboot_pin, cfg_.reboot_active_high ? HIGH : LOW);
    if (engine_) {
      engine_->recordPanelReboot(now_ms, auto_installer_chord);
    }
    Serial.printf("[ECP-HW] Panel reboot relay ASSERTED on GPIO%u for %lu ms (auto_chord=%d)\n",
                  cfg_.reboot_pin, static_cast<unsigned long>(pulse),
                  auto_installer_chord ? 1 : 0);
  }

  bool isRebooting() const { return reboot_active_; }

  uint32_t rebootRemainingMs(uint32_t now_ms) const {
    if (!reboot_active_) return 0;
    int32_t rem = static_cast<int32_t>(reboot_end_ms_ - now_ms);
    return rem > 0 ? static_cast<uint32_t>(rem) : 0;
  }

  uint32_t diagEdges5s() const { return last_diag_edges_; }
  uint32_t diagMinPulseUs() const { return last_diag_min_pulse_; }
  uint32_t diagMonEdges5s() const { return last_diag_mon_edges_; }
  uint8_t diagLastErrByte() const { return last_err_byte_; }
  uint32_t diagErrByteCount() const { return err_byte_count_; }
  int diagRxLevel() const { return gpio_get_level(static_cast<gpio_num_t>(cfg_.rx_pin)); }
  int diagMonLevel() const { return gpio_get_level(static_cast<gpio_num_t>(cfg_.monitor_pin)); }

  struct RxPulse {
    uint32_t dur_us;
    uint8_t level;
  };
  size_t copyRecentRxPulses(RxPulse* out, size_t max_n) const {
    size_t n = 0;
    size_t head = rx_pulse_head_;
    size_t start = (head >= max_n) ? (head - max_n) : 0;
    for (size_t i = start; i < head && n < max_n; ++i) {
      out[n].dur_us = rx_pulses_[i & (kRxPulseCap - 1)].dur_us;
      out[n].level = rx_pulses_[i & (kRxPulseCap - 1)].level;
      n++;
    }
    return n;
  }

  void lock() {
    if (engine_mux_) xSemaphoreTake(engine_mux_, portMAX_DELAY);
  }
  void unlock() {
    if (engine_mux_) xSemaphoreGive(engine_mux_);
  }

 private:
  static constexpr size_t kEdgeBufSize = 256;
  static constexpr uint32_t kBitTimeUs = 208;  // 1,000,000 / 4800 = 208.33 us

  void setupRebootPin() {
    pinMode(cfg_.reboot_pin, OUTPUT);
    digitalWrite(cfg_.reboot_pin, cfg_.reboot_active_high ? LOW : HIGH);
  }

  void setupUart() {
    uart_config_t uart_config = {};
    uart_config.baud_rate = 4800;
    uart_config.data_bits = UART_DATA_8_BITS;
    uart_config.parity = UART_PARITY_EVEN;
    uart_config.stop_bits = UART_STOP_BITS_2;
    uart_config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    uart_config.source_clk = UART_SCLK_DEFAULT;

    uart_driver_install(UART_NUM_1, 512, 256, 24, &uart_queue_, 0);
    uart_param_config(UART_NUM_1, &uart_config);
    uart_set_pin(UART_NUM_1, cfg_.tx_pin, cfg_.rx_pin, UART_PIN_NO_CHANGE,
                 UART_PIN_NO_CHANGE);

    uint32_t inv_mask = 0;
    if (cfg_.invert_rx) inv_mask |= UART_SIGNAL_RXD_INV;
    if (cfg_.invert_tx) inv_mask |= UART_SIGNAL_TXD_INV;
    uart_set_line_inverse(UART_NUM_1, inv_mask);

    // Keep RX floating (no internal pull-up) so the 47k inline resistor doesn't
    // form a ~1.7V voltage divider when the panel pulls Yellow to 0V.
    gpio_set_pull_mode(static_cast<gpio_num_t>(cfg_.rx_pin), GPIO_FLOATING);
  }

  void setupMonitorIsr() {
    s_instance_ = this;
    // Keep Monitor floating (no internal pull-up) so the 47k inline resistor
    // doesn't form a ~1.7V voltage divider when keypads pull Green to 0V.
    pinMode(cfg_.monitor_pin, INPUT);
    attachInterrupt(digitalPinToInterrupt(cfg_.monitor_pin), onMonitorEdgeIsr,
                    CHANGE);
  }

  void setupRxDiagIsr() {
    attachInterrupt(digitalPinToInterrupt(cfg_.rx_pin), onRxDiagEdgeIsr,
                    CHANGE);
  }

  static void IRAM_ATTR onRxDiagEdgeIsr() {
    EcpHardware* self = s_instance_;
    if (!self) return;
    uint32_t now_us = static_cast<uint32_t>(esp_timer_get_time());
    uint32_t dt = now_us - self->rx_last_edge_us_;
    if (self->rx_last_edge_us_ != 0 && dt >= 5 && dt < self->rx_min_pulse_us_) {
      self->rx_min_pulse_us_ = dt;
    }
    if (self->rx_last_edge_us_ != 0) {
      int raw = gpio_get_level(static_cast<gpio_num_t>(self->cfg_.rx_pin));
      uint8_t prev_lvl = self->cfg_.invert_rx ? (raw ? 1 : 0) : (raw ? 0 : 1);
      size_t idx = self->rx_pulse_head_ & (kRxPulseCap - 1);
      self->rx_pulses_[idx].dur_us = dt;
      self->rx_pulses_[idx].level = prev_lvl;
      self->rx_pulse_head_++;
    }
    self->rx_last_edge_us_ = now_us;
    self->rx_edge_count_++;
  }

  void printUnsyncedDiag(uint32_t now_ms) {
    if (!engine_ || engine_->state().ecp_synced) return;
    if ((now_ms - last_diag_ms_) < 5000) return;
    last_diag_ms_ = now_ms;
    last_diag_edges_ = rx_edge_count_;
    last_diag_min_pulse_ = (rx_min_pulse_us_ == UINT32_MAX) ? 0 : rx_min_pulse_us_;
    last_diag_mon_edges_ = mon_edge_total_;
    rx_edge_count_ = 0;
    rx_min_pulse_us_ = UINT32_MAX;
    mon_edge_total_ = 0;
  }

  static void IRAM_ATTR onMonitorEdgeIsr() {
    EcpHardware* self = s_instance_;
    if (!self) return;
    uint32_t now_us = static_cast<uint32_t>(esp_timer_get_time());
    int raw_lvl = gpio_get_level(static_cast<gpio_num_t>(self->cfg_.monitor_pin));
    uint8_t lvl = self->cfg_.invert_mon ? (raw_lvl ? 0 : 1) : (raw_lvl ? 1 : 0);

    size_t next = (self->edge_head_ + 1) & (kEdgeBufSize - 1);
    self->mon_edge_total_++;
    if (next != self->edge_tail_) {
      self->edges_[self->edge_head_].timestamp_us = now_us;
      self->edges_[self->edge_head_].level = lvl;
      self->edge_head_ = next;
    }
  }

  void processUartEvents(uint32_t now_ms) {
    if (!uart_queue_ || !engine_) return;
    uart_event_t ev;
    uint8_t buf[64];

    int max_events = 64;
    while (max_events-- > 0 && xQueueReceive(uart_queue_, &ev, 0) == pdTRUE) {
      switch (ev.type) {
        case UART_DATA: {
          int n = uart_read_bytes(UART_NUM_1, buf,
                                  ev.size < sizeof(buf) ? ev.size : sizeof(buf),
                                  0);
          for (int i = 0; i < n; ++i) {
            last_rx_activity_ms_ = now_ms;
            bool polled_us = engine_->feedRxByte(buf[i], now_ms);
            if (polled_us && engine_->hasPendingKeys()) {
              transmitPendingKeypadPacket(now_ms);
            }
          }
          break;
        }
        case UART_PARITY_ERR: {
          uint8_t err_b = 0;
          int got = uart_read_bytes(UART_NUM_1, &err_b, 1, 0);
          if (got > 0) {
            last_err_byte_ = err_b;
            err_byte_count_++;
          }
          engine_->reportParityError(now_ms, "RX(GPIO4)");
          uart_flush_input(UART_NUM_1);
          break;
        }
        case UART_BREAK:
        case UART_FRAME_ERR: {
          // VISTA-20P sends a ~12ms LOW break on Yellow right before its keypad poll slots.
          if (ev.type == UART_FRAME_ERR) {
            uint8_t dummy = 0;
            uart_read_bytes(UART_NUM_1, &dummy, 1, 0);
            frame_err_streak_++;
            if (frame_err_streak_ >= 12) {
              engine_->reportFramingError(now_ms, "RX(GPIO4)");
              frame_err_streak_ = 0;
            }
          }
          if (engine_->state().ecp_synced && engine_->hasPendingKeys() &&
              (now_ms - last_poll_req_ms_) > 150) {
            sendPollRequestPulse(now_ms);
          }
          break;
        }
        case UART_FIFO_OVF:
        case UART_BUFFER_FULL:
          uart_flush_input(UART_NUM_1);
          xQueueReset(uart_queue_);
          break;
        default:
          break;
      }
      if (ev.type == UART_DATA) {
        frame_err_streak_ = 0;
      }
    }
  }

  void transmitPendingKeypadPacket(uint32_t now_ms) {
    uint8_t pkt[16];
    size_t len = engine_->popKeypadReplyPacket(pkt, sizeof(pkt), now_ms);
    if (len == 0) return;

    // Brief 1.5ms turnaround guard after panel F6 <addr> byte
    delayMicroseconds(1500);

    // Check Green bus idle before asserting TX (active-low bus idles HIGH = 1)
    int mon_raw = digitalRead(cfg_.monitor_pin);
    bool bus_busy = cfg_.invert_mon ? (mon_raw == HIGH) : (mon_raw == LOW);
    if (bus_busy) {
      engine_->reportCollision(now_ms);
      return;
    }

    suppress_mon_until_ms_ = now_ms + 40;
    uart_write_bytes(UART_NUM_1, reinterpret_cast<const char*>(pkt), len);
    uart_wait_tx_done(UART_NUM_1, pdMS_TO_TICKS(35));
  }

  static uint8_t addrPollMaskSlot0(uint8_t addr) {
    return (addr > 7) ? 0xFFU : static_cast<uint8_t>(0xFFU ^ (1U << addr));
  }
  static uint8_t addrPollMaskSlot1(uint8_t addr) {
    if (addr < 8) return 0x00U;
    if (addr > 15) return 0xFFU;
    return static_cast<uint8_t>(0xFFU ^ (1U << (addr - 8)));
  }
  static uint8_t addrPollMaskSlot2(uint8_t addr) {
    if (addr < 16 || addr > 23) return 0x00U;
    return static_cast<uint8_t>(0xFFU ^ (1U << (addr - 16)));
  }

  void sendPollRequestPulse(uint32_t now_ms) {
    // Bus-timing capture showed a 4,102 us Yellow LOW sync pulse followed by an
    // 830 us HIGH window before the next frame starts. Pulse Green LOW for 400 us
    // immediately inside that 830 us window to request an F6 keypad poll.
    suppress_mon_until_ms_ = now_ms + 20;

    gpio_num_t tx_g = static_cast<gpio_num_t>(cfg_.tx_pin);
    int active_lvl = cfg_.invert_tx ? 1 : 0;
    int inactive_lvl = cfg_.invert_tx ? 0 : 1;

    esp_rom_delay_us(100);
    gpio_reset_pin(tx_g);
    gpio_set_direction(tx_g, GPIO_MODE_OUTPUT);
    gpio_set_level(tx_g, active_lvl);
    esp_rom_delay_us(400);
    gpio_set_level(tx_g, inactive_lvl);

    uart_set_pin(UART_NUM_1, cfg_.tx_pin, cfg_.rx_pin, UART_PIN_NO_CHANGE,
                 UART_PIN_NO_CHANGE);
    uint32_t inv_mask = 0;
    if (cfg_.invert_rx) inv_mask |= UART_SIGNAL_RXD_INV;
    if (cfg_.invert_tx) inv_mask |= UART_SIGNAL_TXD_INV;
    uart_set_line_inverse(UART_NUM_1, inv_mask);

    last_poll_req_ms_ = now_ms;
  }

  void processPollRequestPulse(uint32_t now_ms) {
    if (!engine_ || !engine_->hasPendingKeys()) return;
    if (engine_->state().ecp_synced &&
        (now_ms - last_poll_req_ms_) > 350 &&
        (now_ms - last_rx_activity_ms_) >= 4 &&
        (now_ms - last_rx_activity_ms_) <= 18) {
      sendPollRequestPulse(now_ms);
    }
  }

  void processMonitorEdges(uint32_t now_ms) {
    // Reconstruct 4800 8E2 bytes from captured edge transitions on GPIO 10
    while (edge_tail_ != edge_head_) {
      MonEdge e{edges_[edge_tail_].timestamp_us, edges_[edge_tail_].level};
      edge_tail_ = (edge_tail_ + 1) & (kEdgeBufSize - 1);

      if (now_ms < suppress_mon_until_ms_) {
        mon_in_byte_ = false;
        continue;
      }

      if (!mon_in_byte_) {
        // Falling edge (1 -> 0) marks UART Start Bit
        if (e.level == 0) {
          mon_in_byte_ = true;
          mon_start_us_ = e.timestamp_us;
          mon_last_edge_us_ = e.timestamp_us;
          mon_cur_level_ = 0;
          mon_bits_sampled_ = 0;
          mon_shift_ = 0;
        }
      } else {
        // Fill bits up to this edge's timestamp
        sampleMonBitsUntil(e.timestamp_us, now_ms);
        mon_cur_level_ = e.level;
        mon_last_edge_us_ = e.timestamp_us;
      }
    }

    // Flush trailing high idle bits after final rising edge of a frame
    if (mon_in_byte_) {
      uint32_t now_us = static_cast<uint32_t>(esp_timer_get_time());
      if ((now_us - mon_start_us_) >= (12U * kBitTimeUs)) {
        sampleMonBitsUntil(now_us, now_ms);
        mon_in_byte_ = false;
      }
    }
  }

  void sampleMonBitsUntil(uint32_t edge_us, uint32_t now_ms) {
    // Bit 0 center is +1.5 bit times from start edge: 312us, then +208us per bit
    // Total bits after start: 8 data + 1 even parity + 2 stop = 11 bits
    while (mon_bits_sampled_ < 10) {
      uint32_t sample_offset_us = 312U + mon_bits_sampled_ * kBitTimeUs;
      if ((edge_us - mon_start_us_) < sample_offset_us) {
        break;
      }
      if (mon_bits_sampled_ < 8) {
        if (mon_cur_level_) {
          mon_shift_ |= static_cast<uint8_t>(1U << mon_bits_sampled_);
        }
      } else if (mon_bits_sampled_ == 8) {
        mon_parity_bit_ = mon_cur_level_;
      } else if (mon_bits_sampled_ == 9) {
        // Stop bit 1 must be HIGH (1)
        if (mon_cur_level_ == 1 && engine_) {
          uint8_t ones = __builtin_popcount(mon_shift_) + mon_parity_bit_;
          if ((ones & 1U) == 0U) {
            engine_->feedMonitorByte(mon_shift_, now_ms);
          }
        }
        mon_in_byte_ = false;
        break;
      }
      mon_bits_sampled_++;
    }
  }

  void processRebootRelay(uint32_t now_ms) {
    if (reboot_active_ && static_cast<int32_t>(now_ms - reboot_end_ms_) >= 0) {
      reboot_active_ = false;
      digitalWrite(cfg_.reboot_pin, cfg_.reboot_active_high ? LOW : HIGH);
      Serial.printf("[ECP-HW] Panel reboot relay RELEASED on GPIO%u (power restored)\n",
                    cfg_.reboot_pin);
    }
  }

  static EcpHardware* s_instance_;

  BridgeConfig cfg_;
  EcpEngine* engine_ = nullptr;
  QueueHandle_t uart_queue_ = nullptr;
  SemaphoreHandle_t engine_mux_ = nullptr;

  volatile MonEdge edges_[kEdgeBufSize];
  volatile size_t edge_head_ = 0;
  size_t edge_tail_ = 0;

  bool mon_in_byte_ = false;
  uint32_t mon_start_us_ = 0;
  uint32_t mon_last_edge_us_ = 0;
  uint8_t mon_cur_level_ = 1;
  uint8_t mon_bits_sampled_ = 0;
  uint8_t mon_shift_ = 0;
  uint8_t mon_parity_bit_ = 0;

  uint32_t frame_err_streak_ = 0;
  uint32_t last_rx_activity_ms_ = 0;
  uint32_t last_poll_req_ms_ = 0;
  uint32_t suppress_mon_until_ms_ = 0;

  volatile uint32_t rx_edge_count_ = 0;
  volatile uint32_t rx_last_edge_us_ = 0;
  volatile uint32_t rx_min_pulse_us_ = UINT32_MAX;
  volatile uint32_t mon_edge_total_ = 0;
  uint32_t last_diag_ms_ = 0;
  uint32_t last_diag_edges_ = 0;
  uint32_t last_diag_min_pulse_ = 0;
  uint32_t last_diag_mon_edges_ = 0;
  uint8_t last_err_byte_ = 0;
  uint32_t err_byte_count_ = 0;

  static constexpr size_t kRxPulseCap = 64;
  volatile RxPulse rx_pulses_[kRxPulseCap];
  volatile size_t rx_pulse_head_ = 0;

  bool reboot_active_ = false;
  uint32_t reboot_end_ms_ = 0;
  WiringSelfTestResult selftest_;
};

inline EcpHardware* EcpHardware::s_instance_ = nullptr;

}  // namespace vista
