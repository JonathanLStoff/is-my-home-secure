#pragma once

#include <Arduino.h>
#include "esp32-hal-rgb-led.h"
#include "ecp_protocol.h"

namespace vista {

class StatusLed {
 public:
  void begin(uint8_t pin, bool grb_order = true) {
    pin_ = pin;
    grb_order_ = grb_order;
    last_r_ = 255;
    last_g_ = 255;
    last_b_ = 255;
    applyColor(0, 0, 0);
  }

  void setOrderGrb(bool grb) { grb_order_ = grb; }

  void update(LedState state, uint32_t now_ms) {
    current_state_ = state;
    uint8_t r = 0, g = 0, b = 0;

    switch (state) {
      case LedState::IDLE_FLASHING_BLUE: {
        // 1 Hz blink (500ms ON / 500ms OFF) RGB(0, 0, 180) when no ECP signal is present
        bool on = ((now_ms / 500U) % 2U) == 0U;
        b = on ? 180 : 0;
        break;
      }
      case LedState::SYNC_SOLID_GREEN: {
        // Solid 50% brightness green (128 / 255) on good ECP sync
        g = 128;
        break;
      }
      case LedState::ERROR_FLASHING_RED: {
        // Fast 4 Hz blink (125ms ON / 125ms OFF) on bus/framing/parity/collision error
        bool on = ((now_ms / 125U) % 2U) == 0U;
        r = on ? 200 : 0;
        break;
      }
    }

    applyColor(r, g, b);
  }

  LedState currentState() const { return current_state_; }

 private:
  void applyColor(uint8_t r, uint8_t g, uint8_t b) {
    if (r == last_r_ && g == last_g_ && b == last_b_) return;
    last_r_ = r;
    last_g_ = g;
    last_b_ = b;
    rgbLedWriteOrdered(pin_,
                       grb_order_ ? LED_COLOR_ORDER_GRB : LED_COLOR_ORDER_RGB,
                       r, g, b);
  }

  uint8_t pin_ = 8;
  bool grb_order_ = true;
  LedState current_state_ = LedState::IDLE_FLASHING_BLUE;
  uint8_t last_r_ = 0;
  uint8_t last_g_ = 0;
  uint8_t last_b_ = 0;
};

}  // namespace vista
