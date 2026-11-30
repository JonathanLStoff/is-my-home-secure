# VISTA-20P & ADT Panel ECP Bridge (ESP32-C6) — Build, Test & Flash Makefile

SKETCH_NAME   := vista_ecp_bridge
SKETCH_DIR    := firmware/$(SKETCH_NAME)
BUILD_DIR     := build/esp32c6
HOST_TEST_BIN := build/test_firmware_host

# ESP32-C6 Dual USB-C 4MB board (1.9MB APP + OTA + NVS via min_spiffs)
FQBN          ?= esp32:esp32:esp32c6:FlashSize=4M,PartitionScheme=min_spiffs
PORT          ?=
BAUD          ?= 460800
BACKUP_FILE   ?= backup/adthack-config-backup.json
HOST          ?=
API_PASSWORD  ?= adthack

ARDUINO_CLI   ?= arduino-cli
PYTHON        ?= $(shell command -v python 2>/dev/null | grep -v WindowsApps || command -v python3 2>/dev/null | grep -v WindowsApps || command -v python 2>/dev/null || echo python3)
CXX           ?= g++

# Auto-locate ArduinoJson header path for host-side C++ unit tests
ARDUINO_JSON_INC := $(shell $(PYTHON) -c "import glob, os; p = glob.glob(os.path.expanduser('~/Documents/Arduino/libraries/ArduinoJson/src')) + glob.glob(os.path.expanduser('~/Arduino/libraries/ArduinoJson/src')); print(p[0] if p else '')" 2>/dev/null)

PORT_ARG := $(if $(strip $(PORT)),--port $(PORT),)
HOST_ARG := $(if $(strip $(HOST)),--host $(HOST) --api-password $(API_PASSWORD),)

.PHONY: all build flash flash-nostub port monitor backup restore test test-host test-ha clean help

all: build

help:
	@echo "VISTA-20P & ADT Panel ECP Bridge (ESP32-C6)"
	@echo ""
	@echo "Targets:"
	@echo "  make build         Compile ESP32-C6 firmware into $(BUILD_DIR)/"
	@echo "  make flash         Build & flash ESP32-C6 (auto-detects USB port; auto --no-stub fallback)"
	@echo "  make flash-nostub  Build & flash ESP32-C6 forcing --no-stub @ 115200 baud"
	@echo "  make port          Print auto-detected ESP32 serial port"
	@echo "  make monitor       Open 115200-baud serial console"
	@echo "  make backup        Export persistent NVS config backup to $(BACKUP_FILE)"
	@echo "  make restore       Restore NVS config backup from $(BACKUP_FILE)"
	@echo "  make test          Run host C++ firmware tests + Home Assistant Python tests"
	@echo "  make clean         Remove build artifacts"
	@echo ""
	@echo "Overrides: PORT=COM4  BAUD=115200  FQBN=$(FQBN)  HOST=adthack.local  BACKUP_FILE=..."

build:
	@mkdir -p $(BUILD_DIR)
	$(ARDUINO_CLI) compile --fqbn "$(FQBN)" --output-dir "$(BUILD_DIR)" "$(SKETCH_DIR)"

port:
	@$(PYTHON) scripts/esp32_tool.py port $(PORT_ARG)

flash: build
	$(PYTHON) scripts/esp32_tool.py flash $(PORT_ARG) --baud $(BAUD) --build-dir "$(BUILD_DIR)" --sketch "$(SKETCH_NAME)"

flash-nostub: build
	$(PYTHON) scripts/esp32_tool.py flash $(PORT_ARG) --baud 115200 --no-stub --build-dir "$(BUILD_DIR)" --sketch "$(SKETCH_NAME)"

monitor:
	$(PYTHON) scripts/esp32_tool.py monitor $(PORT_ARG) --baud 115200

backup:
	$(PYTHON) scripts/esp32_tool.py backup $(PORT_ARG) $(HOST_ARG) --file "$(BACKUP_FILE)"

restore:
	$(PYTHON) scripts/esp32_tool.py restore $(PORT_ARG) $(HOST_ARG) --file "$(BACKUP_FILE)"

test: test-host test-ha

test-host:
	@mkdir -p build
	$(CXX) -std=c++17 -O2 -Wall -Wextra \
		-I"$(SKETCH_DIR)" \
		$(if $(ARDUINO_JSON_INC),-I"$(ARDUINO_JSON_INC)",) \
		tests/test_firmware_host.cpp "$(SKETCH_DIR)/ecp_protocol.cpp" \
		-o "$(HOST_TEST_BIN)"
	./$(HOST_TEST_BIN)

test-ha:
	$(PYTHON) -m unittest discover -s tests -p "test_*.py" -v

clean:
	rm -rf build
