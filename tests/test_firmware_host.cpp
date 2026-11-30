#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "config_backup.h"
#include "ecp_protocol.h"

namespace {

void buildF7Packet(uint8_t out[45], uint8_t numeric_code, uint8_t b6,
                   uint8_t b7, uint8_t b8, const char* l1, const char* l2,
                   uint32_t addr_mask = (1UL << 16) | (1UL << 17)) {
  memset(out, 0, 45);
  out[0] = 0xF7;
  out[1] = static_cast<uint8_t>(addr_mask & 0xFFU);
  out[2] = static_cast<uint8_t>((addr_mask >> 8) & 0xFFU);
  out[3] = static_cast<uint8_t>((addr_mask >> 16) & 0xFFU);
  out[4] = static_cast<uint8_t>((addr_mask >> 24) & 0xFFU);
  out[5] = numeric_code;
  out[6] = b6;
  out[7] = b7;
  out[8] = b8;
  out[10] = 0;

  for (size_t i = 0; i < 16; ++i) {
    out[12 + i] = (l1 && i < strlen(l1)) ? static_cast<uint8_t>(l1[i]) : ' ';
    out[28 + i] = (l2 && i < strlen(l2)) ? static_cast<uint8_t>(l2[i]) : ' ';
  }
  out[44] = vista::EcpEngine::computeTwosComplementChecksum(out, 44);
}

void feedPacket(vista::EcpEngine& eng, const uint8_t* pkt, size_t len,
                uint32_t now_ms) {
  for (size_t i = 0; i < len; ++i) {
    eng.feedRxByte(pkt[i], now_ms);
  }
}

void testLedAndF7Decoding() {
  vista::EcpEngine eng;
  assert(eng.computeLedState(100) == vista::LedState::IDLE_FLASHING_BLUE);

  // Real VISTA-20P READY + AC OK + CHIME + SYSTEM_FLAG (b7=0x14, b8=0x28)
  uint8_t f7[45];
  buildF7Packet(f7, 0x08, 0x00, 0x14, 0x28, "****DISARMED****",
                "  READY TO ARM  ");
  feedPacket(eng, f7, 45, 1000);

  const auto& st = eng.state();
  assert(st.ecp_synced);
  assert(st.ready);
  assert(st.disarmed);
  assert(!st.armed_away);
  assert(!st.armed_stay);
  assert(st.ac_power);
  assert(st.chime);
  assert(strcmp(vista::EcpEngine::alarmStateString(st), "disarmed") == 0);
  assert(eng.computeLedState(1200) == vista::LedState::SYNC_SOLID_GREEN);

  // Open Zone 02 fault (numeric_code BCD 0x02, b7=0x00, b8=0x08 AC OK)
  buildF7Packet(f7, 0x02, 0x00, 0x00, 0x08, "FAULT 02 FRONT  ",
                "DOOR            ");
  feedPacket(eng, f7, 45, 2000);
  assert(!st.ready);
  assert(eng.zone(2).open);
  assert(eng.zone(2).fault_count == 1);

  // Armed Away (b8=0x0C -> AC_POWER 0x08 | ARMED_AWAY 0x04)
  buildF7Packet(f7, 0x08, 0x00, 0x04, 0x0C, "ARMED ***AWAY***",
                "MAY EXIT NOW    ");
  feedPacket(eng, f7, 45, 3000);
  assert(st.armed_away);
  assert(!st.disarmed);
  assert(strcmp(vista::EcpEngine::alarmStateString(st), "armed_away") == 0);

  // Bad checksum -> Flashing Red error hold for 3000ms, then back to Green/Blue
  f7[44] ^= 0x55;
  feedPacket(eng, f7, 45, 3500);
  assert(st.checksum_errors == 1);
  assert(eng.computeLedState(4000) == vista::LedState::ERROR_FLASHING_RED);
  assert(eng.computeLedState(6600) == vista::LedState::SYNC_SOLID_GREEN);
  eng.tick(9000);
  assert(eng.computeLedState(9000) == vista::LedState::IDLE_FLASHING_BLUE);
}

void testInstallerCodeReadbackAndKeypadTx() {
  vista::EcpEngine eng;
  eng.setKeypadAddress(17);

  // Queue installer chord ('!' -> 0x0D) and verify F6 poll response
  assert(eng.sendInstallerChord(500));
  assert(!eng.feedRxByte(0xF6, 510));
  assert(eng.feedRxByte(17, 512));

  uint8_t reply[16];
  size_t rlen = eng.popKeypadReplyPacket(reply, sizeof(reply), 515);
  assert(rlen == 4);
  assert((reply[0] & 0x3FU) == 17);
  assert(reply[1] == 2);
  assert(reply[2] == 0x0D);  // '* + #' simultaneous chord
  uint32_t sum = 0;
  for (size_t i = 0; i < rlen; ++i) sum += reply[i];
  assert((sum & 0xFFU) == 0);

  // Request #20 installer code readback and feed 4 two-digit display frames (6-3-2-1)
  assert(eng.requestInstallerCodeReadback(1000));
  const char* steps[4] = {"06              ", "03              ",
                          "02              ", "01              "};
  uint8_t f7[45];
  for (int i = 0; i < 4; ++i) {
    buildF7Packet(f7, 0x20, 0x01, 0x00, 0x48, "20              ", steps[i]);
    feedPacket(eng, f7, 45, 2000 + i * 1000);
  }
  assert(strcmp(eng.state().captured_installer_code, "6321") == 0);
}

void testHistoryRingCapAndWrap() {
  vista::EcpEngine eng;
  assert(eng.history().memoryBytes() < 1024 * 1024);
  for (uint32_t i = 0; i < vista::kHistoryCapacity + 50; ++i) {
    eng.history().push(i * 10, vista::SignalSource::SYSTEM, 0x01, "TEST",
                       nullptr, 0, "ring wrap entry");
  }
  assert(eng.history().size() == vista::kHistoryCapacity);
  assert(eng.history().at(0).seq <
         eng.history().at(vista::kHistoryCapacity - 1).seq);
}

void testConfigBackupRoundTripAndTamperDetection() {
  vista::BridgeConfig orig;
  vista::copyConfigStr(orig.wifi_ssid, sizeof(orig.wifi_ssid), "MyHomeIoT");
  vista::copyConfigStr(orig.wifi_password, sizeof(orig.wifi_password),
                       "s3cr3t-psk!");
  vista::copyConfigStr(orig.hostname, sizeof(orig.hostname), "adthack");
  vista::copyConfigStr(orig.api_password, sizeof(orig.api_password),
                       "ha-token-99");
  orig.keypad_addr = 19;
  orig.reboot_pulse_ms = 6500;
  orig.invert_rx = false;
  orig.invert_tx = true;
  orig.mqtt_enabled = true;
  vista::copyConfigStr(orig.mqtt_host, sizeof(orig.mqtt_host), "192.168.1.50");
  orig.mqtt_port = 1884;
  vista::copyConfigStr(orig.mqtt_user, sizeof(orig.mqtt_user), "mqttuser");
  vista::copyConfigStr(orig.mqtt_password, sizeof(orig.mqtt_password),
                       "mqttpass");
  vista::copyConfigStr(orig.mqtt_prefix, sizeof(orig.mqtt_prefix),
                       "home/vista");

  char json_buf[1600];
  size_t n = vista::serializeConfigBackup(orig, "40:4C:CA:55:6C:CC", 12345,
                                          json_buf, sizeof(json_buf), true);
  assert(n > 100);

  vista::BridgeConfig restored;
  char err[64] = "";
  bool ok = vista::deserializeConfigBackup(json_buf, strlen(json_buf), restored,
                                           err, sizeof(err), true);
  assert(ok);
  assert(strcmp(err, "") == 0);
  assert(strcmp(restored.wifi_ssid, "MyHomeIoT") == 0);
  assert(strcmp(restored.wifi_password, "s3cr3t-psk!") == 0);
  assert(strcmp(restored.hostname, "adthack") == 0);
  assert(strcmp(restored.api_password, "ha-token-99") == 0);
  assert(restored.keypad_addr == 19);
  assert(restored.reboot_pulse_ms == 6500);
  assert(restored.mqtt_enabled == true);
  assert(strcmp(restored.mqtt_host, "192.168.1.50") == 0);
  assert(restored.mqtt_port == 1884);
  assert(strcmp(restored.mqtt_prefix, "home/vista") == 0);
  assert(vista::computeConfigCrc32(orig) ==
         vista::computeConfigCrc32(restored));

  // Corrupting any value without updating CRC32 must fail validation
  char tampered[1600];
  strcpy(tampered, json_buf);
  char* pos = strstr(tampered, "MyHomeIoT");
  assert(pos != nullptr);
  pos[0] = 'X';

  vista::BridgeConfig dummy;
  bool bad_ok = vista::deserializeConfigBackup(tampered, strlen(tampered),
                                               dummy, err, sizeof(err), true);
  assert(!bad_ok);
  assert(strcmp(err, "crc32_mismatch") == 0);
}

}  // namespace

int main() {
  testLedAndF7Decoding();
  testInstallerCodeReadbackAndKeypadTx();
  testHistoryRingCapAndWrap();
  testConfigBackupRoundTripAndTamperDetection();
  printf("[PASS] All host ECP protocol & config backup/restore tests passed.\n");
  return 0;
}
