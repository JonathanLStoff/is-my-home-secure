/*
 * ESP32-C6 UART1 Passive RX Sniffer
 * ---------------------------------
 * Listens to a 3.3V TTL UART TX line (e.g., Resideo alarm panel) on GPIO7
 * using UART1 (receive-only) and prints timestamped hex + ASCII dumps to
 * the USB-Serial-JTAG console.
 *
 * Wiring:
 *   Panel TX  --[1kohm series resistor]--> ESP32-C6 GPIO7 (UART1 RX)
 *   Panel GND ----------------------------> ESP32-C6 GND
 *   (Do NOT connect ESP32 TX or VCC to the panel.)
 */

#include <Arduino.h>
#include <driver/gpio.h>

// ---------------------------------------------------------------------------
// Configuration
// ---------------------------------------------------------------------------
#define PANEL_BAUD      115200   // Common rates to try: 115200, 57600, 38400, 9600
#define PANEL_RX_PIN    7        // GPIO7 (non-strapping pin on ESP32-C6)
#define RX_BUF_SIZE     4096     // Large RX ring buffer to avoid drops during boot bursts

#define BYTES_PER_LINE  16       // Hex + ASCII bytes per output line
#define IDLE_FLUSH_MS   20       // Flush partial line after 20 ms of RX silence

// Use USB-Serial-JTAG for console output.
// With CDCOnBoot=cdc, `Serial` is already HWCDC (USB-Serial-JTAG).
// Otherwise, instantiate HWCDC directly for USB-Serial-JTAG.
#if ARDUINO_USB_CDC_ON_BOOT
  #define CONSOLE Serial
#else
  static HWCDC USBSerial;
  #define CONSOLE USBSerial
#endif

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------
static uint8_t  lineBuf[BYTES_PER_LINE];
static size_t   lineLen = 0;
static uint32_t lineStartMs = 0;
static uint32_t lastByteMs = 0;
static uint32_t totalRxBytes = 0;

static volatile uint32_t edgeCount = 0;
static volatile uint32_t lastEdgeUs = 0;
static volatile uint32_t minPulseUs = UINT32_MAX;
static uint32_t lastStatusMs = 0;

void IRAM_ATTR onRxEdge() {
  uint32_t now = micros();
  uint32_t dt = now - lastEdgeUs;
  if (lastEdgeUs != 0 && dt >= 2 && dt < minPulseUs) {
    minPulseUs = dt;
  }
  lastEdgeUs = now;
  edgeCount++;
}

static void flushLine() {
  if (lineLen == 0) {
    return;
  }

  // Timestamp (millis at first byte of this line)
  CONSOLE.printf("[%08lu] ", (unsigned long)lineStartMs);

  // Hex column (16 bytes, extra space after byte 8)
  for (size_t i = 0; i < BYTES_PER_LINE; i++) {
    if (i == 8) {
      CONSOLE.print(' ');
    }
    if (i < lineLen) {
      CONSOLE.printf("%02X ", lineBuf[i]);
    } else {
      CONSOLE.print("   ");
    }
  }

  // ASCII column
  CONSOLE.print(" |");
  for (size_t i = 0; i < lineLen; i++) {
    uint8_t b = lineBuf[i];
    CONSOLE.print((b >= 0x20 && b <= 0x7E) ? (char)b : '.');
  }
  CONSOLE.println('|');

  lineLen = 0;
}

void setup() {
  CONSOLE.begin(115200);
  delay(200);

  // Attach edge-detection diagnostic on GPIO7 before UART1 routing
  pinMode(PANEL_RX_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PANEL_RX_PIN), onRxEdge, CHANGE);

  // Configure UART1: RX on GPIO7, TX disabled (-1), 8N1, standard idle-high polarity
  Serial1.setRxBufferSize(RX_BUF_SIZE);
  Serial1.begin(PANEL_BAUD, SERIAL_8N1, PANEL_RX_PIN, -1, false);

  // Enable internal pull-up on RX pin without disturbing GPIO matrix routing
  gpio_pulldown_dis((gpio_num_t)PANEL_RX_PIN);
  gpio_pullup_en((gpio_num_t)PANEL_RX_PIN);

  CONSOLE.println();
  CONSOLE.println("========================================");
  CONSOLE.println("  ESP32-C6 UART1 Passive Sniffer");
  CONSOLE.printf ("  RX: GPIO%d | %d 8N1 | Pull-up: ON\n", PANEL_RX_PIN, PANEL_BAUD);
  CONSOLE.println("========================================");
}

void loop() {
  while (Serial1.available() > 0) {
    int c = Serial1.read();
    if (c < 0) {
      break;
    }

    uint32_t now = millis();
    if (lineLen == 0) {
      lineStartMs = now;
    }
    lastByteMs = now;
    totalRxBytes++;
    lineBuf[lineLen++] = (uint8_t)c;

    if (lineLen >= BYTES_PER_LINE) {
      flushLine();
    }
  }

  uint32_t now = millis();
  if (lineLen > 0 && (now - lastByteMs) >= IDLE_FLUSH_MS) {
    flushLine();
  }

  // Print periodic link diagnostic when idle so we can verify GPIO7 activity & pulse width
  if (lineLen == 0 && (now - lastStatusMs) >= 2000) {
    lastStatusMs = now;
    uint32_t edges = edgeCount;
    uint32_t minUs = minPulseUs;
    int level = gpio_get_level((gpio_num_t)PANEL_RX_PIN);
    if (minUs == UINT32_MAX) {
      CONSOLE.printf("[%08lu] [diag] GPIO%d=%s | edges=%lu | uart_rx=%lu\n",
                     (unsigned long)now, PANEL_RX_PIN, level ? "HIGH" : "LOW",
                     (unsigned long)edges, (unsigned long)totalRxBytes);
    } else {
      uint32_t estBaud = 1000000UL / minUs;
      CONSOLE.printf("[%08lu] [diag] GPIO%d=%s | edges=%lu | min_pulse=%luus (~%lu baud) | uart_rx=%lu\n",
                     (unsigned long)now, PANEL_RX_PIN, level ? "HIGH" : "LOW",
                     (unsigned long)edges, (unsigned long)minUs,
                     (unsigned long)estBaud, (unsigned long)totalRxBytes);
    }
  }
}
