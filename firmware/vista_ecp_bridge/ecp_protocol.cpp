#include "ecp_protocol.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

namespace vista {

namespace {

void copySafe(char* dst, size_t dst_size, const char* src) {
  if (!dst || dst_size == 0) return;
  if (!src) {
    dst[0] = '\0';
    return;
  }
  size_t n = strlen(src);
  if (n >= dst_size) n = dst_size - 1;
  memcpy(dst, src, n);
  dst[n] = '\0';
}

bool containsCaseInsensitive(const char* haystack, const char* needle) {
  if (!haystack || !needle || !*needle) return false;
  size_t nlen = strlen(needle);
  for (const char* p = haystack; *p; ++p) {
    size_t i = 0;
    while (i < nlen && p[i] &&
           tolower(static_cast<unsigned char>(p[i])) ==
               tolower(static_cast<unsigned char>(needle[i]))) {
      ++i;
    }
    if (i == nlen) return true;
  }
  return false;
}

int parseTwoDigitAfterKeyword(const char* text, const char* kw) {
  if (!text || !kw) return -1;
  size_t kwlen = strlen(kw);
  for (const char* p = text; *p; ++p) {
    size_t i = 0;
    while (i < kwlen && p[i] &&
           tolower(static_cast<unsigned char>(p[i])) ==
               tolower(static_cast<unsigned char>(kw[i]))) {
      ++i;
    }
    if (i == kwlen) {
      const char* d = p + kwlen;
      while (*d == ' ' || *d == ':') ++d;
      if (isdigit(static_cast<unsigned char>(d[0])) &&
          isdigit(static_cast<unsigned char>(d[1]))) {
        return (d[0] - '0') * 10 + (d[1] - '0');
      }
      if (isdigit(static_cast<unsigned char>(d[0]))) {
        return d[0] - '0';
      }
    }
  }
  return -1;
}

uint8_t bcdOrByteToZone(uint8_t val) {
  uint8_t hi = (val >> 4) & 0x0F;
  uint8_t lo = val & 0x0F;
  if (hi <= 9 && lo <= 9) {
    uint8_t bcd = hi * 10 + lo;
    if (bcd >= 1 && bcd <= kMaxZones) return bcd;
  }
  if (val >= 1 && val <= kMaxZones) return val;
  return 0;
}

}  // namespace

SignalHistoryRing::SignalHistoryRing() { clear(); }

void SignalHistoryRing::clear() {
  head_ = 0;
  count_ = 0;
}

void SignalHistoryRing::push(uint32_t timestamp_ms, SignalSource src,
                             uint8_t pkt_type, const char* tag,
                             const uint8_t* raw, size_t raw_len,
                             const char* summary) {
  size_t write_idx = (head_ + count_) % kHistoryCapacity;
  if (count_ == kHistoryCapacity) {
    write_idx = head_;
    head_ = (head_ + 1) % kHistoryCapacity;
  } else {
    ++count_;
  }

  HistoryRecord& rec = records_[write_idx];
  rec.seq = ++next_seq_;
  rec.timestamp_ms = timestamp_ms;
  rec.source = src;
  rec.packet_type = pkt_type;
  rec.raw_len = static_cast<uint8_t>(
      raw_len > kMaxRawFrameBytes ? kMaxRawFrameBytes : raw_len);
  memset(rec.raw, 0, sizeof(rec.raw));
  if (raw && rec.raw_len > 0) {
    memcpy(rec.raw, raw, rec.raw_len);
  }
  copySafe(rec.tag, sizeof(rec.tag), tag);
  copySafe(rec.summary, sizeof(rec.summary), summary);
}

const HistoryRecord& SignalHistoryRing::at(size_t logical_index) const {
  static const HistoryRecord kEmpty{};
  if (logical_index >= count_) return kEmpty;
  size_t phys = (head_ + logical_index) % kHistoryCapacity;
  return records_[phys];
}

EcpEngine::EcpEngine() {
  for (size_t i = 0; i < kMaxZones; ++i) {
    zones_[i].zone = static_cast<uint8_t>(i + 1);
    // Pre-register standard VISTA-20P wired zones 1..8 as known baseline zones
    zones_[i].seen = (i < 8);
  }
  history_.push(0, SignalSource::SYSTEM, 0x00, "BOOT", nullptr, 0,
                "ECP protocol engine initialized (4800 8E2, addr 17)");
}

const ZoneInfo& EcpEngine::zone(size_t zone_num_1based) const {
  static const ZoneInfo kInvalidZone{};
  if (zone_num_1based < 1 || zone_num_1based > kMaxZones) return kInvalidZone;
  return zones_[zone_num_1based - 1];
}

void EcpEngine::resetRxParser() {
  rx_len_ = 0;
  rx_expected_ = 0;
}

uint8_t EcpEngine::computeTwosComplementChecksum(const uint8_t* data,
                                                 size_t len) {
  uint32_t sum = 0;
  for (size_t i = 0; i < len; ++i) {
    sum += data[i];
  }
  return static_cast<uint8_t>((0x100U - (sum & 0xFFU)) & 0xFFU);
}

bool EcpEngine::charToKeycode(char c, uint8_t& out_code) {
  if (c >= '0' && c <= '9') {
    out_code = static_cast<uint8_t>(c - '0');
    return true;
  }
  switch (c) {
    case '*':
      out_code = 0x0A;
      return true;
    case '#':
      out_code = 0x0B;
      return true;
    case '!':  // Simultaneous '*' + '#' installer recovery chord (Keypair B)
    case 'M':
    case 'm':
      out_code = 0x0D;
      return true;
    case 'F':  // '*' + '1' Fire chord (Keypair A)
    case 'f':
      out_code = 0x0C;
      return true;
    case 'P':  // '#' + '3' Police/Panic chord (Keypair C)
    case 'p':
      out_code = 0x0E;
      return true;
    case 'G':
    case 'g':
      out_code = 0x0F;
      return true;
    case 'A':
    case 'a':
      out_code = 0x1C;
      return true;
    case 'B':
    case 'b':
      out_code = 0x1D;
      return true;
    case 'C':
    case 'c':
      out_code = 0x1E;
      return true;
    case 'D':
    case 'd':
      out_code = 0x1F;
      return true;
    default:
      return false;
  }
}

const char* EcpEngine::alarmStateString(const PanelState& st) {
  if (st.triggered || st.fire_alarm) return "triggered";
  if (st.armed_away) return "armed_away";
  if (st.armed_night) return "armed_night";
  if (st.armed_stay || st.armed_instant) return "armed_home";
  if (st.in_programming) return "programming";
  return "disarmed";
}

const char* EcpEngine::ledStateString(LedState st) {
  switch (st) {
    case LedState::IDLE_FLASHING_BLUE:
      return "flashing_blue";
    case LedState::SYNC_SOLID_GREEN:
      return "solid_green";
    case LedState::ERROR_FLASHING_RED:
      return "flashing_red";
  }
  return "flashing_blue";
}

const char* EcpEngine::sourceString(SignalSource src) {
  switch (src) {
    case SignalSource::PANEL_RX:
      return "RX";
    case SignalSource::BRIDGE_TX:
      return "TX";
    case SignalSource::KEYPAD_MON:
      return "MON";
    case SignalSource::SYSTEM:
      return "SYS";
    case SignalSource::BUS_ERROR:
      return "ERR";
  }
  return "SYS";
}

LedState EcpEngine::computeLedState(uint32_t now_ms) const {
  if (state_.has_seen_error &&
      (now_ms - state_.last_error_ms) < kErrorHoldMs) {
    return LedState::ERROR_FLASHING_RED;
  }
  if (state_.has_seen_frame &&
      (now_ms - state_.last_valid_frame_ms) < kSyncTimeoutMs) {
    return LedState::SYNC_SOLID_GREEN;
  }
  return LedState::IDLE_FLASHING_BLUE;
}

bool EcpEngine::feedRxByte(uint8_t byte, uint32_t now_ms) {
  // Inter-byte gap > 80ms resets partial frame assembly
  if (rx_len_ > 0 && (now_ms - state_.last_rx_byte_ms) > 80) {
    resetRxParser();
  }
  state_.last_rx_byte_ms = now_ms;

  if (rx_len_ == 0) {
    // Ignore sync zero pulses between packets unless inside a frame
    if (byte == 0x00 || byte == 0xFF) {
      return false;
    }
    if (byte == 0xF7) {
      rx_buf_[0] = byte;
      rx_len_ = 1;
      rx_expected_ = 45;
      rx_frame_start_ms_ = now_ms;
      return false;
    }
    if (byte == 0xF6) {
      rx_buf_[0] = byte;
      rx_len_ = 1;
      rx_expected_ = 2;
      rx_frame_start_ms_ = now_ms;
      return false;
    }
    if (byte == 0xF2) {
      rx_buf_[0] = byte;
      rx_len_ = 1;
      rx_expected_ = 0;  // Length determined by byte 1
      rx_frame_start_ms_ = now_ms;
      return false;
    }
    if (byte == 0xF0) {
      rx_buf_[0] = byte;
      rx_len_ = 1;
      rx_expected_ = 2;
      rx_frame_start_ms_ = now_ms;
      return false;
    }
    if (byte == 0xFB) {
      rx_buf_[0] = byte;
      rx_len_ = 1;
      rx_expected_ = 5;  // 5881 RF supervision/sensor frame (5 bytes)
      rx_frame_start_ms_ = now_ms;
      return false;
    }
    if (byte == 0xF8 || byte == 0xF9 || byte == 0xFA) {
      rx_buf_[0] = byte;
      rx_len_ = 1;
      rx_expected_ = 0;  // Determined dynamically from header bytes
      rx_frame_start_ms_ = now_ms;
      return false;
    }
    return false;
  }

  if (rx_len_ < sizeof(rx_buf_)) {
    rx_buf_[rx_len_++] = byte;
  } else {
    resetRxParser();
    return false;
  }

  // Dynamic length for 0xF2 AUI extended frames: byte[1] is payload length
  if (rx_buf_[0] == 0xF2 && rx_len_ == 2) {
    size_t payload_len = rx_buf_[1];
    if (payload_len < 2 || payload_len > 44) {
      resetRxParser();
      return false;
    }
    rx_expected_ = payload_len + 2;
  }
  if ((rx_buf_[0] == 0xF8 || rx_buf_[0] == 0xF9) && rx_len_ == 3) {
    size_t payload_len = rx_buf_[2];
    if (payload_len > 48) {
      resetRxParser();
      return false;
    }
    rx_expected_ = 3 + payload_len;
  } else if (rx_buf_[0] == 0xFA && rx_len_ == 5) {
    // 0xFA expander frames are 6 bytes, or 7 bytes when extended relay/cmd bit is set
    bool extra = ((rx_buf_[2] & 0x01U) != 0) || (rx_buf_[4] == 0x00) ||
                 (rx_buf_[4] == 0x0D);
    rx_expected_ = extra ? 7 : 6;
  }

  // 0xF6 <addr> poll complete
  if (rx_buf_[0] == 0xF6 && rx_len_ == 2) {
    uint8_t polled_addr = rx_buf_[1] & 0x3F;
    state_.last_polled_addr = polled_addr;
    if (polled_addr < 32) {
      state_.active_keypad_mask |= (1UL << polled_addr);
    }
    state_.rx_frames_ok++;
    state_.last_valid_frame_ms = now_ms;
    state_.has_seen_frame = true;
    state_.ecp_synced = true;

    char summary[96];
    snprintf(summary, sizeof(summary), "Device poll F6 -> addr %u%s",
             static_cast<unsigned>(polled_addr),
             (polled_addr == keypad_addr_) ? " [OUR KEYPAD]" : "");
    // Only record F6 in history when for our keypad or pending keys to avoid flooding
    if (polled_addr == keypad_addr_ && hasPendingKeys()) {
      history_.push(now_ms, SignalSource::PANEL_RX, 0xF6, "F6_POLL", rx_buf_, 2,
                    summary);
    }
    resetRxParser();

    if (pending_auto_installer_chord_ &&
        (now_ms - reboot_started_ms_) <= 50000) {
      pending_auto_installer_chord_ = false;
      sendInstallerChord(now_ms);
    }
    return (polled_addr == keypad_addr_);
  }

  if (rx_expected_ > 0 && rx_len_ >= rx_expected_) {
    uint8_t hdr = rx_buf_[0];
    size_t flen = rx_len_;
    resetRxParser();

    if (hdr == 0xF7) {
      parseF7Frame(rx_buf_, flen, now_ms);
    } else if (hdr == 0xF2) {
      parseF2Frame(rx_buf_, flen, now_ms);
    } else {
      parseAuxFrame(rx_buf_, flen, now_ms);
    }
  }

  return false;
}

void EcpEngine::parseF7Frame(const uint8_t* buf, size_t len, uint32_t now_ms) {
  if (len < 45) return;

  uint32_t sum = 0;
  for (size_t i = 0; i < 45; ++i) {
    sum += buf[i];
  }
  if ((sum & 0xFFU) != 0) {
    state_.checksum_errors++;
    state_.last_error_ms = now_ms;
    state_.has_seen_error = true;
    char msg[96];
    snprintf(msg, sizeof(msg),
             "F7 checksum mismatch (sum mod 256 = 0x%02X, expected 0x00)",
             static_cast<unsigned>(sum & 0xFFU));
    history_.push(now_ms, SignalSource::BUS_ERROR, 0xF7, "CHK_ERR", buf, len,
                  msg);
    emitEvent("bus_error", 0);
    return;
  }

  bool prev_synced = state_.ecp_synced;
  const char* prev_alarm_state = alarmStateString(state_);
  char prev_l1[17];
  char prev_l2[17];
  copySafe(prev_l1, sizeof(prev_l1), state_.line1);
  copySafe(prev_l2, sizeof(prev_l2), state_.line2);

  state_.rx_frames_ok++;
  state_.last_valid_frame_ms = now_ms;
  state_.has_seen_frame = true;
  state_.ecp_synced = true;

  // Bytes 1..4: 32-bit keypad target address mask (little-endian bitmask 0..31)
  uint32_t mask = static_cast<uint32_t>(buf[1]) |
                  (static_cast<uint32_t>(buf[2]) << 8) |
                  (static_cast<uint32_t>(buf[3]) << 16) |
                  (static_cast<uint32_t>(buf[4]) << 24);
  if (mask != 0) {
    state_.active_keypad_mask |= mask;
    if (mask & ((1UL << 1) | (1UL << 2) | (1UL << 5) | (1UL << 6))) {
      state_.aui_detected = true;
    }
  }

  state_.numeric_code = buf[5];
  state_.beep_mode = buf[6] & 0x07;
  state_.armed_night = (buf[6] & 0x10) != 0;

  // Byte 7 & Byte 8 status bitmasks (Honeywell VISTA-20P ECP F7 specification)
  uint8_t b7 = buf[7];
  uint8_t b8 = buf[8];
  state_.armed_stay = (b7 & 0x80) != 0;
  state_.low_battery = (b7 & 0x40) != 0;
  bool fire_zone_bit = (b7 & 0x20) != 0;
  state_.ready = (b7 & 0x10) != 0;
  bool system_flag = (b7 & 0x04) != 0;
  state_.check_trouble = (b7 & 0x02) != 0;
  bool fire_bit = (b7 & 0x01) != 0;

  state_.armed_instant = (b8 & 0x80) != 0;
  state_.in_programming = (b8 & 0x40) != 0;
  state_.chime = (b8 & 0x20) != 0;
  state_.bypass_active = (b8 & 0x10) != 0;
  state_.ac_power = (b8 & 0x08) != 0;
  state_.armed_away = (b8 & 0x04) != 0;
  bool zone_alarm = !system_flag && ((b8 & 0x02) != 0);
  bool in_alarm = (b8 & 0x01) != 0;

  state_.fire_alarm = fire_bit || fire_zone_bit;
  state_.entry_exit_delay =
      (state_.armed_away || state_.armed_stay) &&
      (state_.beep_mode >= 1 && state_.beep_mode <= 3);
  state_.triggered = in_alarm || zone_alarm || state_.fire_alarm ||
                     (state_.beep_mode == 7);

  state_.prompt_pos = buf[10];
  // Bytes 12..27 = Line 1, Bytes 28..43 = Line 2 (mask bit 7 cursor/attr)
  for (size_t i = 0; i < 16; ++i) {
    uint8_t c1 = buf[12 + i] & 0x7F;
    uint8_t c2 = buf[28 + i] & 0x7F;
    state_.line1[i] = (c1 >= 0x20 && c1 <= 0x7E) ? static_cast<char>(c1) : ' ';
    state_.line2[i] = (c2 >= 0x20 && c2 <= 0x7E) ? static_cast<char>(c2) : ' ';
  }
  state_.line1[16] = '\0';
  state_.line2[16] = '\0';

  parseDisplayTextInsights(state_.line1, state_.line2, now_ms);

  state_.disarmed =
      !(state_.armed_away || state_.armed_stay || state_.armed_night ||
        state_.armed_instant);

  // Reconcile cleared system-wide flags back onto tracked zones
  for (size_t i = 0; i < kMaxZones; ++i) {
    bool z_changed = false;
    if (state_.ready && zones_[i].open) {
      zones_[i].open = false;
      z_changed = true;
    }
    if (!state_.check_trouble && zones_[i].check) {
      zones_[i].check = false;
      z_changed = true;
    }
    if (!state_.bypass_active && zones_[i].bypass) {
      zones_[i].bypass = false;
      z_changed = true;
    }
    if (!state_.triggered && zones_[i].alarm) {
      zones_[i].alarm = false;
      z_changed = true;
    }
    // Age out multi-zone open flags if panel is actively cycling F7 faults without this zone
    if (!state_.ready && zones_[i].open && zones_[i].last_seen_open_ms > 0 &&
        (now_ms - zones_[i].last_seen_open_ms) > 15000) {
      zones_[i].open = false;
      z_changed = true;
    }
    if (z_changed) {
      zones_[i].last_change_ms = now_ms;
      emitEvent("zone_change", static_cast<int>(i + 1));
    }
  }

  if (!state_.ready && !state_.in_programming && state_.numeric_code > 0) {
    uint8_t z = bcdOrByteToZone(state_.numeric_code);
    if (z >= 1 && z <= kMaxZones) {
      bool is_fault = !state_.armed_away && !state_.armed_stay &&
                      !state_.check_trouble && !state_.triggered && !system_flag;
      if (is_fault || state_.check_trouble || state_.triggered ||
          state_.bypass_active) {
        updateZoneFault(z,
                        is_fault || state_.triggered,
                        state_.check_trouble,
                        state_.bypass_active && !is_fault,
                        state_.triggered,
                        now_ms);
      }
    }
  }

  // Trigger auto '*+#' chord if reboot recovery is armed and bus just came alive
  if (pending_auto_installer_chord_ &&
      (now_ms - reboot_started_ms_) <= 50000) {
    pending_auto_installer_chord_ = false;
    sendInstallerChord(now_ms);
  }

  bool display_changed =
      (strcmp(prev_l1, state_.line1) != 0) ||
      (strcmp(prev_l2, state_.line2) != 0);
  const char* new_alarm_state = alarmStateString(state_);
  bool state_changed =
      !prev_synced || (strcmp(prev_alarm_state, new_alarm_state) != 0);

  if (display_changed || state_changed || (state_.rx_frames_ok <= 3)) {
    char summary[kMaxDecodedText];
    snprintf(summary, sizeof(summary), "[%s%s%s] \"%s\" | \"%s\"",
             new_alarm_state,
             state_.ready ? " RDY" : "",
             state_.ac_power ? " AC" : " NO-AC",
             state_.line1, state_.line2);
    history_.push(now_ms, SignalSource::PANEL_RX, 0xF7, "F7_STATUS", buf, 45,
                  summary);
  }

  if (state_changed || display_changed) {
    emitEvent("status_change", 0);
  }
}

void EcpEngine::parseDisplayTextInsights(const char* l1, const char* l2,
                                         uint32_t now_ms) {
  char combined[36];
  snprintf(combined, sizeof(combined), "%s %s", l1, l2);

  if (containsCaseInsensitive(combined, "NO AC")) {
    state_.ac_power = false;
  }
  if (containsCaseInsensitive(combined, "SYSTEM LO BAT") ||
      containsCaseInsensitive(combined, "LOW BAT")) {
    state_.low_battery = true;
  }
  if (containsCaseInsensitive(combined, "CHIME")) {
    state_.chime = true;
  }
  if (containsCaseInsensitive(combined, "DISARMED")) {
    state_.armed_away = false;
    state_.armed_stay = false;
    state_.armed_night = false;
    state_.armed_instant = false;
  }
  if (containsCaseInsensitive(combined, "ARMED") &&
      containsCaseInsensitive(combined, "AWAY")) {
    state_.armed_away = true;
  }
  if (containsCaseInsensitive(combined, "ARMED") &&
      containsCaseInsensitive(combined, "STAY")) {
    state_.armed_stay = true;
  }

  // Detect Zone numbers from alpha text ("FAULT 02", "CHECK 05", "BYPAS 03", "ALARM 01")
  int fz = parseTwoDigitAfterKeyword(combined, "FAULT");
  if (fz >= 1 && fz <= static_cast<int>(kMaxZones)) {
    updateZoneFault(static_cast<uint8_t>(fz), true, false, false, false,
                    now_ms);
  }
  int cz = parseTwoDigitAfterKeyword(combined, "CHECK");
  if (cz >= 1 && cz <= static_cast<int>(kMaxZones)) {
    updateZoneFault(static_cast<uint8_t>(cz), false, true, false, false,
                    now_ms);
    state_.check_trouble = true;
  }
  int bz = parseTwoDigitAfterKeyword(combined, "BYPAS");
  if (bz >= 1 && bz <= static_cast<int>(kMaxZones)) {
    updateZoneFault(static_cast<uint8_t>(bz), false, false, true, false,
                    now_ms);
  }
  int az = parseTwoDigitAfterKeyword(combined, "ALARM");
  if (az >= 1 && az <= static_cast<int>(kMaxZones)) {
    updateZoneFault(static_cast<uint8_t>(az), true, false, false, true, now_ms);
    state_.triggered = true;
  }

  // Detect Installer Programming mode prompts (e.g. "20" field prompt or "INSTALLER CODE")
  if (containsCaseInsensitive(combined, "INSTALLER") ||
      containsCaseInsensitive(combined, "PROGRAM") ||
      (l1[0] == '2' && l1[1] == '0' && l1[2] == ' ')) {
    state_.in_programming = true;
  } else if (containsCaseInsensitive(combined, "DISARMED") ||
             containsCaseInsensitive(combined, "READY TO ARM")) {
    state_.in_programming = false;
    state_.installer_readback_active = false;
  }

  // Capture #20 Installer Code 4-step two-digit readback ("00" .. "09")
  if (state_.installer_readback_active) {
    // Look for a standalone two-digit value 00..09 in line1 or line2
    int digit_val = -1;
    const char* lines[2] = {l2, l1};
    for (int li = 0; li < 2 && digit_val < 0; ++li) {
      const char* s = lines[li];
      for (int i = 0; i < 15; ++i) {
        if (s[i] == '0' && isdigit(static_cast<unsigned char>(s[i + 1]))) {
          bool left_ok = (i == 0 || !isdigit(static_cast<unsigned char>(s[i - 1])));
          bool right_ok = (i + 2 >= 16 || !isdigit(static_cast<unsigned char>(s[i + 2])));
          if (left_ok && right_ok) {
            digit_val = s[i + 1] - '0';
            break;
          }
        }
      }
    }

    if (digit_val >= 0 && digit_val <= 9) {
      bool new_step = (digit_val != last_readback_val_) ||
                      ((now_ms - last_readback_step_ms_) >= 900);
      if (new_step && state_.installer_digit_count < 4) {
        state_.installer_digits[state_.installer_digit_count++] =
            static_cast<uint8_t>(digit_val);
        last_readback_val_ = digit_val;
        last_readback_step_ms_ = now_ms;

        if (state_.installer_digit_count == 4) {
          state_.captured_installer_code[0] =
              static_cast<char>('0' + (state_.installer_digits[0] % 10U));
          state_.captured_installer_code[1] =
              static_cast<char>('0' + (state_.installer_digits[1] % 10U));
          state_.captured_installer_code[2] =
              static_cast<char>('0' + (state_.installer_digits[2] % 10U));
          state_.captured_installer_code[3] =
              static_cast<char>('0' + (state_.installer_digits[3] % 10U));
          state_.captured_installer_code[4] = '\0';
          state_.installer_readback_active = false;
          char msg[96];
          snprintf(msg, sizeof(msg),
                   "Captured #20 Installer Code readback: %s",
                   state_.captured_installer_code);
          history_.push(now_ms, SignalSource::SYSTEM, 0x20, "INST_CODE",
                        state_.installer_digits, 4, msg);
          emitEvent("installer_code_captured", 0);
        }
      }
    }
  }
}

void EcpEngine::parseF2Frame(const uint8_t* buf, size_t len, uint32_t now_ms) {
  if (len < 4) return;
  uint32_t sum = 0;
  for (size_t i = 0; i < len; ++i) sum += buf[i];
  if ((sum & 0xFFU) != 0) {
    state_.checksum_errors++;
    state_.last_error_ms = now_ms;
    state_.has_seen_error = true;
    history_.push(now_ms, SignalSource::BUS_ERROR, 0xF2, "F2_CHK_ERR", buf, len,
                  "AUI F2 extended frame checksum error");
    return;
  }

  state_.aui_detected = true;
  state_.rx_frames_ok++;
  state_.last_valid_frame_ms = now_ms;
  state_.has_seen_frame = true;
  state_.ecp_synced = true;

  char ascii[64];
  size_t ai = 0;
  for (size_t i = 2; i + 1 < len && ai + 1 < sizeof(ascii); ++i) {
    uint8_t c = buf[i] & 0x7F;
    if (c >= 0x20 && c <= 0x7E) {
      ascii[ai++] = static_cast<char>(c);
    }
  }
  ascii[ai] = '\0';

  char summary[kMaxDecodedText];
  snprintf(summary, sizeof(summary), "AUI/Touchscreen F2 frame (%uB): %s",
           static_cast<unsigned>(len), ai > 0 ? ascii : "binary metadata");
  history_.push(now_ms, SignalSource::PANEL_RX, 0xF2, "F2_AUI", buf, len,
                summary);
}

void EcpEngine::parseAuxFrame(const uint8_t* buf, size_t len, uint32_t now_ms) {
  if (len == 0) return;
  uint8_t hdr = buf[0];
  state_.rx_frames_ok++;
  state_.last_valid_frame_ms = now_ms;
  state_.has_seen_frame = true;
  state_.ecp_synced = true;

  if (hdr == 0xF9 || hdr == 0xFB) {
    state_.lrr_detected = true;
  } else if (hdr == 0xF8 || hdr == 0xFA) {
    state_.rf_expander_detected = true;
  }

  char summary[kMaxDecodedText];
  snprintf(summary, sizeof(summary),
           "Auxiliary bus frame 0x%02X (%s, %u bytes)",
           static_cast<unsigned>(hdr),
           (hdr == 0xF9 || hdr == 0xFB) ? "LRR/CellGuard" : "Zone/RF Expander",
           static_cast<unsigned>(len));
  history_.push(now_ms, SignalSource::PANEL_RX, hdr, "AUX_BUS", buf, len,
                summary);
}

void EcpEngine::feedMonitorByte(uint8_t byte, uint32_t now_ms) {
  if (mon_len_ > 0 && (now_ms - mon_last_byte_ms_) > 50) {
    mon_len_ = 0;
  }
  mon_last_byte_ms_ = now_ms;

  if (mon_len_ == 0 && (byte == 0xFF || byte == 0x00)) {
    return;
  }
  if (mon_len_ < sizeof(mon_buf_)) {
    mon_buf_[mon_len_++] = byte;
  }

  // Keypad response packet: [hdr, count_plus_1, keys..., chksum]
  if (mon_len_ >= 3) {
    uint8_t len_field = mon_buf_[1];
    if (len_field >= 2 && len_field <= 16) {
      size_t total_expected = static_cast<size_t>(len_field) + 2;
      if (mon_len_ >= total_expected) {
        uint32_t sum = 0;
        for (size_t i = 0; i < total_expected; ++i) sum += mon_buf_[i];
        if ((sum & 0xFFU) == 0) {
          uint8_t src_addr = mon_buf_[0] & 0x3F;
          if (src_addr < 32) {
            state_.active_keypad_mask |= (1UL << src_addr);
          }
          state_.mon_frames_ok++;
          char keys_str[32];
          size_t ki = 0;
          for (size_t i = 2; i + 1 < total_expected && ki + 2 < sizeof(keys_str);
               ++i) {
            uint8_t kc = mon_buf_[i];
            if (kc <= 9)
              keys_str[ki++] = static_cast<char>('0' + kc);
            else if (kc == 0x0A)
              keys_str[ki++] = '*';
            else if (kc == 0x0B)
              keys_str[ki++] = '#';
            else if (kc == 0x0D || kc == 0x0C)
              keys_str[ki++] = '!';
            else
              keys_str[ki++] = '?';
          }
          keys_str[ki] = '\0';

          char summary[kMaxDecodedText];
          snprintf(summary, sizeof(summary),
                   "Keypad addr %u TX keys: \"%s\"",
                   static_cast<unsigned>(src_addr), keys_str);
          history_.push(now_ms, SignalSource::KEYPAD_MON, mon_buf_[0],
                        "MON_KEYS", mon_buf_, total_expected, summary);
          emitEvent("keypad_monitor", 0);
        }
        mon_len_ = 0;
      }
    } else if (mon_len_ >= 8) {
      mon_len_ = 0;
    }
  }
}

void EcpEngine::updateZoneFault(uint8_t zone_num, bool open, bool check,
                                bool bypass, bool alarm, uint32_t now_ms) {
  if (zone_num < 1 || zone_num > kMaxZones) return;
  ZoneInfo& z = zones_[zone_num - 1];
  bool changed = (!z.seen) || (z.open != open) || (z.check != check) ||
                 (z.bypass != bypass) || (z.alarm != alarm);
  if (open && !z.open) {
    z.fault_count++;
  }
  z.seen = true;
  z.open = open;
  if (open) {
    z.last_seen_open_ms = now_ms;
  }
  z.check = check;
  z.bypass = bypass;
  z.alarm = alarm;
  if (changed) {
    z.last_change_ms = now_ms;
    char summary[kMaxDecodedText];
    snprintf(summary, sizeof(summary),
             "Zone %02u -> %s%s%s%s (faults=%lu)",
             static_cast<unsigned>(zone_num),
             open ? "OPEN" : "CLOSED",
             bypass ? " [BYPASS]" : "",
             check ? " [CHECK]" : "",
             alarm ? " [ALARM]" : "",
             static_cast<unsigned long>(z.fault_count));
    history_.push(now_ms, SignalSource::SYSTEM, zone_num, "ZONE", &zone_num, 1,
                  summary);
    emitEvent("zone_change", static_cast<int>(zone_num));
  }
}

void EcpEngine::tick(uint32_t now_ms) {
  bool synced_now = state_.has_seen_frame &&
                    ((now_ms - state_.last_valid_frame_ms) < kSyncTimeoutMs);
  if (synced_now != state_.ecp_synced) {
    state_.ecp_synced = synced_now;
    emitEvent("sync_change", 0);
  }
  if (state_.installer_readback_active &&
      (now_ms - last_readback_step_ms_) > 15000) {
    state_.installer_readback_active = false;
  }
}

void EcpEngine::reportFramingError(uint32_t now_ms, const char* channel) {
  state_.framing_errors++;
  state_.last_error_ms = now_ms;
  state_.has_seen_error = true;
  char msg[80];
  snprintf(msg, sizeof(msg), "UART framing error on %s",
           channel ? channel : "RX");
  history_.push(now_ms, SignalSource::BUS_ERROR, 0xFE, "FRAME_ERR", nullptr, 0,
                msg);
  emitEvent("bus_error", 0);
}

void EcpEngine::reportParityError(uint32_t now_ms, const char* channel) {
  state_.parity_errors++;
  state_.last_error_ms = now_ms;
  state_.has_seen_error = true;
  char msg[80];
  snprintf(msg, sizeof(msg), "UART 8E2 parity error on %s",
           channel ? channel : "RX");
  history_.push(now_ms, SignalSource::BUS_ERROR, 0xFD, "PARITY_ERR", nullptr, 0,
                msg);
  emitEvent("bus_error", 0);
}

void EcpEngine::reportCollision(uint32_t now_ms) {
  state_.collisions++;
  state_.last_error_ms = now_ms;
  state_.has_seen_error = true;
  history_.push(now_ms, SignalSource::BUS_ERROR, 0xFC, "COLLISION", nullptr, 0,
                "ECP Green-wire bus collision detected during TX");
  emitEvent("bus_error", 0);
}

void EcpEngine::recordPanelReboot(uint32_t now_ms, bool auto_installer_chord) {
  state_.reboot_count++;
  reboot_started_ms_ = now_ms;
  pending_auto_installer_chord_ = auto_installer_chord;
  history_.push(
      now_ms, SignalSource::SYSTEM, 0xEB, "REBOOT", nullptr, 0,
      auto_installer_chord
          ? "Panel power-cycle triggered (auto *+# installer entry armed)"
          : "Panel power-cycle relay triggered");
  emitEvent("panel_reboot", 0);
}

bool EcpEngine::queueRawKeycode(uint8_t keycode, uint32_t /*now_ms*/) {
  if (key_count_ >= kKeyQueueCapacity) return false;
  key_queue_[key_tail_] = keycode;
  key_tail_ = (key_tail_ + 1) % kKeyQueueCapacity;
  ++key_count_;
  return true;
}

bool EcpEngine::queueKeys(const char* keys, uint32_t now_ms) {
  if (!keys || !*keys) return false;
  size_t added = 0;
  for (const char* p = keys; *p; ++p) {
    if (*p == ' ' || *p == '-' || *p == ',') continue;
    uint8_t kc = 0;
    if (charToKeycode(*p, kc)) {
      if (queueRawKeycode(kc, now_ms)) {
        ++added;
      }
    }
  }
  if (added > 0) {
    // Detect '#20' readback sequence so we arm the 4-digit LCD capture parser
    if (strstr(keys, "#20") != nullptr) {
      state_.installer_readback_active = true;
      state_.installer_digit_count = 0;
      last_readback_val_ = -1;
      last_readback_step_ms_ = now_ms;
    }
    if (strstr(keys, "*41*") != nullptr || strstr(keys, "*290") != nullptr) {
      state_.dialer_disabled_inferred = true;
    }
    char summary[kMaxDecodedText];
    snprintf(summary, sizeof(summary), "Queued %u keypad symbol(s) for addr %u: %s",
             static_cast<unsigned>(added),
             static_cast<unsigned>(keypad_addr_), keys);
    history_.push(now_ms, SignalSource::SYSTEM, 0xF6, "QUEUE_TX", nullptr, 0,
                  summary);
    return true;
  }
  return false;
}

size_t EcpEngine::popKeypadReplyPacket(uint8_t* out_buf, size_t max_len,
                                       uint32_t now_ms) {
  if (!out_buf || max_len < 4 || key_count_ == 0) return 0;

  // Send up to 6 keycodes per F6 poll slot
  size_t max_keys = (max_len - 3 < 6) ? (max_len - 3) : 6;
  size_t nkeys = (key_count_ < max_keys) ? key_count_ : max_keys;

  out_buf[0] = static_cast<uint8_t>(((tx_seq_ & 0x03U) << 6) |
                                    (keypad_addr_ & 0x3FU));
  tx_seq_ = (tx_seq_ + 1) & 0x03U;
  out_buf[1] = static_cast<uint8_t>(nkeys + 1);

  for (size_t i = 0; i < nkeys; ++i) {
    out_buf[2 + i] = key_queue_[key_head_];
    key_head_ = (key_head_ + 1) % kKeyQueueCapacity;
    --key_count_;
  }

  size_t pkt_len = nkeys + 3;
  out_buf[pkt_len - 1] = computeTwosComplementChecksum(out_buf, pkt_len - 1);

  state_.tx_frames_sent++;
  char summary[kMaxDecodedText];
  snprintf(summary, sizeof(summary),
           "Sent F6 reply (%u keycode(s), addr=%u, seq=%u)",
           static_cast<unsigned>(nkeys), static_cast<unsigned>(keypad_addr_),
           static_cast<unsigned>((out_buf[0] >> 6) & 0x03U));
  history_.push(now_ms, SignalSource::BRIDGE_TX, 0xF6, "TX_KEYS", out_buf,
                pkt_len, summary);
  return pkt_len;
}

bool EcpEngine::armAway(const char* code, uint32_t now_ms) {
  char buf[24];
  if (code && strlen(code) >= 4) {
    snprintf(buf, sizeof(buf), "%.8s2", code);
  } else {
    snprintf(buf, sizeof(buf), "#2");  // Quick Arm Away
  }
  return queueKeys(buf, now_ms);
}

bool EcpEngine::armStay(const char* code, uint32_t now_ms) {
  char buf[24];
  if (code && strlen(code) >= 4) {
    snprintf(buf, sizeof(buf), "%.8s3", code);
  } else {
    snprintf(buf, sizeof(buf), "#3");  // Quick Arm Stay
  }
  return queueKeys(buf, now_ms);
}

bool EcpEngine::armNight(const char* code, uint32_t now_ms) {
  char buf[24];
  if (code && strlen(code) >= 4) {
    snprintf(buf, sizeof(buf), "%.8s33", code);
  } else {
    snprintf(buf, sizeof(buf), "#33");
  }
  return queueKeys(buf, now_ms);
}

bool EcpEngine::armInstant(const char* code, uint32_t now_ms) {
  char buf[24];
  if (code && strlen(code) >= 4) {
    snprintf(buf, sizeof(buf), "%.8s7", code);
  } else {
    snprintf(buf, sizeof(buf), "#7");
  }
  return queueKeys(buf, now_ms);
}

bool EcpEngine::armMax(const char* code, uint32_t now_ms) {
  char buf[24];
  if (code && strlen(code) >= 4) {
    snprintf(buf, sizeof(buf), "%.8s4", code);
  } else {
    snprintf(buf, sizeof(buf), "#4");
  }
  return queueKeys(buf, now_ms);
}

bool EcpEngine::disarm(const char* code, uint32_t now_ms) {
  if (!code || strlen(code) < 4) return false;
  char buf[24];
  snprintf(buf, sizeof(buf), "%.8s1", code);
  return queueKeys(buf, now_ms);
}

bool EcpEngine::toggleChime(const char* code, uint32_t now_ms) {
  if (!code || strlen(code) < 4) return false;
  char buf[24];
  snprintf(buf, sizeof(buf), "%.8s9", code);
  return queueKeys(buf, now_ms);
}

bool EcpEngine::bypassZone(const char* code, uint8_t zone, uint32_t now_ms) {
  if (!code || strlen(code) < 4 || zone < 1 || zone > kMaxZones) return false;
  char buf[24];
  snprintf(buf, sizeof(buf), "%.8s6%02u", code, static_cast<unsigned>(zone));
  return queueKeys(buf, now_ms);
}

bool EcpEngine::sendInstallerChord(uint32_t now_ms) {
  state_.in_programming = true;
  return queueKeys("!", now_ms);
}

bool EcpEngine::requestInstallerCodeReadback(uint32_t now_ms) {
  return queueKeys("#20", now_ms);
}

bool EcpEngine::setInstallerCode(const char* new_code, uint32_t now_ms) {
  if (!new_code || strlen(new_code) != 4) return false;
  for (size_t i = 0; i < 4; ++i) {
    if (!isdigit(static_cast<unsigned char>(new_code[i]))) return false;
  }
  char buf[16];
  snprintf(buf, sizeof(buf), "*20%s", new_code);
  copySafe(state_.captured_installer_code,
           sizeof(state_.captured_installer_code), new_code);
  return queueKeys(buf, now_ms);
}

bool EcpEngine::setMasterCode(const char* inst_code, const char* new_code,
                              uint32_t now_ms) {
  if (!inst_code || strlen(inst_code) != 4 || !new_code ||
      strlen(new_code) != 4) {
    return false;
  }
  for (size_t i = 0; i < 4; ++i) {
    if (!isdigit(static_cast<unsigned char>(inst_code[i])) ||
        !isdigit(static_cast<unsigned char>(new_code[i]))) {
      return false;
    }
  }
  char buf[20];
  snprintf(buf, sizeof(buf), "%s802%s", inst_code, new_code);
  return queueKeys(buf, now_ms);
}

bool EcpEngine::setUserCode(const char* master_code, uint8_t slot,
                            const char* new_code, uint32_t now_ms) {
  if (!master_code || strlen(master_code) != 4 || slot < 3 || slot > 33 ||
      !new_code || strlen(new_code) != 4) {
    return false;
  }
  for (size_t i = 0; i < 4; ++i) {
    if (!isdigit(static_cast<unsigned char>(master_code[i])) ||
        !isdigit(static_cast<unsigned char>(new_code[i]))) {
      return false;
    }
  }
  char buf[24];
  snprintf(buf, sizeof(buf), "%s8%02u%s", master_code,
           static_cast<unsigned>(slot), new_code);
  return queueKeys(buf, now_ms);
}

bool EcpEngine::deleteUserCode(const char* master_code, uint8_t slot,
                               uint32_t now_ms) {
  if (!master_code || strlen(master_code) != 4 || slot < 3 || slot > 33) {
    return false;
  }
  for (size_t i = 0; i < 4; ++i) {
    if (!isdigit(static_cast<unsigned char>(master_code[i]))) return false;
  }
  char buf[20];
  snprintf(buf, sizeof(buf), "%s8%02u#0", master_code,
           static_cast<unsigned>(slot));
  return queueKeys(buf, now_ms);
}

bool EcpEngine::disarmAndResetPasscodes1234(const char* code, uint32_t now_ms) {
  const char* pin = (code && strlen(code) == 4)
                        ? code
                        : (state_.captured_installer_code[0]
                               ? state_.captured_installer_code
                               : "");
  if (pin[0] == '\0' && !state_.in_programming) {
    return false;
  }
  char seq[48] = "";
  if (!state_.disarmed && pin[0] != '\0') {
    snprintf(seq, sizeof(seq), "%.4s1", pin);
  }
  size_t cur = strlen(seq);
  if (state_.in_programming) {
    snprintf(seq + cur, sizeof(seq) - cur, "*201234*9912348021234");
  } else {
    snprintf(seq + cur, sizeof(seq) - cur, "%.4s800*201234*9912348021234",
             pin);
  }
  copySafe(state_.captured_installer_code,
           sizeof(state_.captured_installer_code), "1234");
  history_.push(now_ms, SignalSource::SYSTEM, 0xF6, "RESET_1234", nullptr, 0,
                "Queued Disarm + Installer (*20) & Master (02) reset to 1234");
  return queueKeys(seq, now_ms);
}

bool EcpEngine::disableDialerCallout(uint32_t now_ms) {
  return queueKeys("*41**42**290", now_ms);
}

bool EcpEngine::enableVirtualKeypad17(uint32_t now_ms) {
  return queueKeys("*19010", now_ms);
}

bool EcpEngine::exitInstallerProgramming(uint32_t now_ms) {
  return queueKeys("*99", now_ms);
}

void EcpEngine::emitEvent(const char* event_type, int zone_id) {
  if (callback_) {
    callback_(event_type, zone_id, callback_ctx_);
  }
}

}  // namespace vista
