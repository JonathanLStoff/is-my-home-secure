#pragma once

#include <stddef.h>
#include <stdint.h>

namespace vista {

static constexpr size_t kMaxZones = 64;
static constexpr size_t kHistoryCapacity = 768;  // ~147 KB (<1 MB cap, safe for ESP32-C6 SRAM)
static constexpr size_t kMaxRawFrameBytes = 48;
static constexpr size_t kMaxDecodedText = 112;
static constexpr size_t kKeyQueueCapacity = 128;

static constexpr uint32_t kSyncTimeoutMs = 5000;
static constexpr uint32_t kErrorHoldMs = 3000;

enum class LedState : uint8_t {
  IDLE_FLASHING_BLUE = 0,  // No ECP signal / bus idle
  SYNC_SOLID_GREEN = 1,    // Valid ECP frames synced (50% green)
  ERROR_FLASHING_RED = 2   // Framing/parity/checksum error or collision
};

enum class SignalSource : uint8_t {
  PANEL_RX = 0,
  BRIDGE_TX = 1,
  KEYPAD_MON = 2,
  SYSTEM = 3,
  BUS_ERROR = 4
};

struct ZoneInfo {
  uint8_t zone = 0;
  bool seen = false;
  bool open = false;
  bool bypass = false;
  bool alarm = false;
  bool check = false;
  uint32_t fault_count = 0;
  uint32_t last_change_ms = 0;
  uint32_t last_seen_open_ms = 0;
};

struct PanelState {
  bool ecp_synced = false;
  bool armed_away = false;
  bool armed_stay = false;
  bool armed_night = false;
  bool armed_instant = false;
  bool ready = false;
  bool disarmed = true;
  bool triggered = false;
  bool fire_alarm = false;
  bool chime = false;
  bool ac_power = true;
  bool low_battery = false;
  bool check_trouble = false;
  bool bypass_active = false;
  bool in_programming = false;
  bool entry_exit_delay = false;
  bool dialer_disabled_inferred = false;

  uint8_t beep_mode = 0;
  uint8_t prompt_pos = 0;
  uint8_t numeric_code = 0;
  uint8_t last_polled_addr = 0;

  char line1[17] = "WAITING FOR ECP ";
  char line2[17] = "BUS SYNC...     ";

  uint32_t active_keypad_mask = 0;
  bool aui_detected = false;
  bool lrr_detected = false;
  bool rf_expander_detected = false;

  // #20 Installer code readback capture
  bool installer_readback_active = false;
  uint8_t installer_digits[4] = {0, 0, 0, 0};
  uint8_t installer_digit_count = 0;
  char captured_installer_code[8] = "";

  // Diagnostic counters
  uint32_t rx_frames_ok = 0;
  uint32_t tx_frames_sent = 0;
  uint32_t mon_frames_ok = 0;
  uint32_t checksum_errors = 0;
  uint32_t framing_errors = 0;
  uint32_t parity_errors = 0;
  uint32_t collisions = 0;
  uint32_t reboot_count = 0;

  uint32_t last_valid_frame_ms = 0;
  uint32_t last_rx_byte_ms = 0;
  uint32_t last_error_ms = 0;
  bool has_seen_frame = false;
  bool has_seen_error = false;
};

struct HistoryRecord {
  uint32_t seq = 0;
  uint32_t timestamp_ms = 0;
  SignalSource source = SignalSource::SYSTEM;
  uint8_t packet_type = 0;
  uint8_t raw_len = 0;
  uint8_t raw[kMaxRawFrameBytes] = {0};
  char tag[12] = "";
  char summary[kMaxDecodedText] = "";
};

class SignalHistoryRing {
 public:
  SignalHistoryRing();
  void clear();
  void push(uint32_t timestamp_ms, SignalSource src, uint8_t pkt_type,
            const char* tag, const uint8_t* raw, size_t raw_len,
            const char* summary);

  size_t size() const { return count_; }
  size_t capacity() const { return kHistoryCapacity; }
  size_t memoryBytes() const { return sizeof(records_); }
  uint32_t totalPushed() const { return next_seq_; }

  // Index 0 = oldest, size()-1 = newest
  const HistoryRecord& at(size_t logical_index) const;

 private:
  HistoryRecord records_[kHistoryCapacity];
  size_t head_ = 0;
  size_t count_ = 0;
  uint32_t next_seq_ = 0;
};

using StateChangeCallback = void (*)(const char* event_type, int zone_id, void* ctx);

class EcpEngine {
 public:
  EcpEngine();

  void setKeypadAddress(uint8_t addr) { keypad_addr_ = addr; }
  uint8_t keypadAddress() const { return keypad_addr_; }

  void setCallback(StateChangeCallback cb, void* ctx) {
    callback_ = cb;
    callback_ctx_ = ctx;
  }

  // Feed incoming byte from VISTA-20P Terminal 7 (Yellow / RX GPIO 4)
  // Returns true if an immediate F6 poll for our keypad_addr was just received.
  bool feedRxByte(uint8_t byte, uint32_t now_ms);

  // Feed incoming byte from VISTA-20P Terminal 6 (Green / Monitor GPIO 10)
  void feedMonitorByte(uint8_t byte, uint32_t now_ms);

  // Periodic housekeeping (timeouts, zone fault aging)
  void tick(uint32_t now_ms);

  // Hardware error hooks
  void reportFramingError(uint32_t now_ms, const char* channel = "RX");
  void reportParityError(uint32_t now_ms, const char* channel = "RX");
  void reportCollision(uint32_t now_ms);
  void recordPanelReboot(uint32_t now_ms, bool auto_installer_chord);

  // LED state machine per specification
  LedState computeLedState(uint32_t now_ms) const;

  // Outbound ECP keypad injection
  bool queueKeys(const char* keys, uint32_t now_ms);
  bool queueRawKeycode(uint8_t keycode, uint32_t now_ms);
  bool hasPendingKeys() const { return key_count_ > 0; }
  size_t pendingKeyCount() const { return key_count_; }

  // Builds the next F6 keypad reply packet for our keypad address and consumes queued keys.
  // Returns number of bytes written to out_buf (0 if nothing to send).
  size_t popKeypadReplyPacket(uint8_t* out_buf, size_t max_len, uint32_t now_ms);

  // High-level panel action helpers
  bool armAway(const char* code, uint32_t now_ms);
  bool armStay(const char* code, uint32_t now_ms);
  bool armNight(const char* code, uint32_t now_ms);
  bool armInstant(const char* code, uint32_t now_ms);
  bool armMax(const char* code, uint32_t now_ms);
  bool disarm(const char* code, uint32_t now_ms);
  bool toggleChime(const char* code, uint32_t now_ms);
  bool bypassZone(const char* code, uint8_t zone, uint32_t now_ms);
  bool sendInstallerChord(uint32_t now_ms);          // '*' + '#' simultaneous (0x0C)
  bool requestInstallerCodeReadback(uint32_t now_ms); // '#20'
  bool setInstallerCode(const char* new_code, uint32_t now_ms); // '*20NNNN'
  bool setMasterCode(const char* inst_code, const char* new_code, uint32_t now_ms);
  bool setUserCode(const char* master_code, uint8_t slot, const char* new_code, uint32_t now_ms);
  bool deleteUserCode(const char* master_code, uint8_t slot, uint32_t now_ms);
  bool disarmAndResetPasscodes1234(const char* code, uint32_t now_ms);
  bool disableDialerCallout(uint32_t now_ms);         // '*41**42**290'
  bool enableVirtualKeypad17(uint32_t now_ms);        // '*19010'
  bool exitInstallerProgramming(uint32_t now_ms);     // '*99'

  // Utility
  static uint8_t computeTwosComplementChecksum(const uint8_t* data, size_t len);
  static bool charToKeycode(char c, uint8_t& out_code);
  static const char* alarmStateString(const PanelState& st);
  static const char* ledStateString(LedState st);
  static const char* sourceString(SignalSource src);

  const PanelState& state() const { return state_; }
  const ZoneInfo& zone(size_t zone_num_1based) const;
  SignalHistoryRing& history() { return history_; }
  const SignalHistoryRing& history() const { return history_; }

 private:
  void resetRxParser();
  void parseF7Frame(const uint8_t* buf, size_t len, uint32_t now_ms);
  void parseF2Frame(const uint8_t* buf, size_t len, uint32_t now_ms);
  void parseAuxFrame(const uint8_t* buf, size_t len, uint32_t now_ms);
  void parseDisplayTextInsights(const char* l1, const char* l2, uint32_t now_ms);
  void updateZoneFault(uint8_t zone_num, bool open, bool check, bool bypass,
                       bool alarm, uint32_t now_ms);
  void emitEvent(const char* event_type, int zone_id = 0);

  uint8_t keypad_addr_ = 17;
  uint8_t tx_seq_ = 0;

  PanelState state_;
  ZoneInfo zones_[kMaxZones];
  SignalHistoryRing history_;

  // Panel RX state machine
  uint8_t rx_buf_[64] = {0};
  size_t rx_len_ = 0;
  size_t rx_expected_ = 0;
  uint32_t rx_frame_start_ms_ = 0;

  // Monitor RX buffer
  uint8_t mon_buf_[32] = {0};
  size_t mon_len_ = 0;
  uint32_t mon_last_byte_ms_ = 0;

  // Outbound key FIFO
  uint8_t key_queue_[kKeyQueueCapacity] = {0};
  size_t key_head_ = 0;
  size_t key_tail_ = 0;
  size_t key_count_ = 0;

  // Auto '*+#' after panel reboot
  bool pending_auto_installer_chord_ = false;
  uint32_t reboot_started_ms_ = 0;

  // Track last #20 displayed value to avoid duplicate captures of same frame redraw
  int last_readback_val_ = -1;
  uint32_t last_readback_step_ms_ = 0;

  StateChangeCallback callback_ = nullptr;
  void* callback_ctx_ = nullptr;
};

}  // namespace vista
