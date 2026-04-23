# =============================================================================
# Makefile — Arduino Leonardo (ATmega32U4) + LUFA CDC
# =============================================================================
#
# Targets:
#   make          Build firmware.elf and firmware.hex
#   make flash    Build and flash to Leonardo via avrdude (avr109 bootloader)
#   make clean    Remove build artefacts
#   make size     Show flash/SRAM usage
#
# Usage:
#   1. Set PORT to your COM port, e.g. PORT = COM3 (Windows) or /dev/ttyACM0
#   2. Run: make flash
#      Press the reset button on Leonardo when avrdude starts connecting.
# =============================================================================

# ---------- User configuration -----------------------------------------------

MCU      = atmega32u4
F_CPU    = 16000000UL
PORT     = COM8          # Change to your port
BAUD     = 57600

# ---------- Paths -------------------------------------------------------------

LUFA_PATH = lib/lufa/LUFA
SRC_DIR   = src
INC_DIR   = include
BUILD_DIR = build

# ---------- Toolchain ---------------------------------------------------------

CC      = avr-gcc
OBJCOPY = avr-objcopy
SIZE    = avr-size

# ---------- Sources -----------------------------------------------------------

# Main firmware sources
C_SRCS = $(SRC_DIR)/leonardo_pwm_ctrl.c \
         $(SRC_DIR)/usb_serial.c

# LUFA CDC Device Class sources
C_SRCS += $(LUFA_PATH)/Drivers/USB/Class/Device/CDCClassDevice.c \
          $(LUFA_PATH)/Drivers/USB/Core/AVR8/Device_AVR8.c \
          $(LUFA_PATH)/Drivers/USB/Core/AVR8/EndpointStream_AVR8.c \
          $(LUFA_PATH)/Drivers/USB/Core/AVR8/Endpoint_AVR8.c \
          $(LUFA_PATH)/Drivers/USB/Core/AVR8/USBController_AVR8.c \
          $(LUFA_PATH)/Drivers/USB/Core/AVR8/USBInterrupt_AVR8.c \
          $(LUFA_PATH)/Drivers/USB/Core/ConfigDescriptors.c \
          $(LUFA_PATH)/Drivers/USB/Core/DeviceStandardReq.c \
          $(LUFA_PATH)/Drivers/USB/Core/Events.c \
          $(LUFA_PATH)/Drivers/USB/Core/USBTask.c

# USB Descriptors (copy from LUFA CDC Device example)
C_SRCS += $(SRC_DIR)/Descriptors.c

# ---------- Compiler flags ----------------------------------------------------

CFLAGS  = -mmcu=$(MCU)
CFLAGS += -DF_CPU=$(F_CPU)
CFLAGS += -DUSE_LUFA_CONFIG_HEADER
CFLAGS += -Os
CFLAGS += -std=c11
CFLAGS += -Wall -Wextra -Wstrict-prototypes
CFLAGS += -ffunction-sections -fdata-sections
CFLAGS += -I$(INC_DIR)
CFLAGS += -I$(SRC_DIR)
CFLAGS += -I$(LUFA_PATH)/..
CFLAGS += -DF_USB=8000000UL

LDFLAGS = -mmcu=$(MCU) -Wl,--gc-sections

# ---------- Object files ------------------------------------------------------

OBJS = $(patsubst %.c, $(BUILD_DIR)/%.o, $(notdir $(C_SRCS)))

# ---------- Rules -------------------------------------------------------------

.PHONY: all flash clean size

all: $(BUILD_DIR)/firmware.hex

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

# Compile each .c to .o in build/
$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: $(LUFA_PATH)/Drivers/USB/Class/Device/%.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: $(LUFA_PATH)/Drivers/USB/Core/AVR8/%.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: $(LUFA_PATH)/Drivers/USB/Core/%.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

# Link
$(BUILD_DIR)/firmware.elf: $(OBJS)
	$(CC) $(LDFLAGS) $^ -o $@

# Convert to Intel HEX
$(BUILD_DIR)/firmware.hex: $(BUILD_DIR)/firmware.elf
	$(OBJCOPY) -O ihex -R .eeprom $< $@

size: $(BUILD_DIR)/firmware.elf
	$(SIZE) --format=avr --mcu=$(MCU) $<

flash: $(BUILD_DIR)/firmware.hex
	@echo ">>> Press RESET on Leonardo now, then this will flash automatically..."
	avrdude -p $(MCU) -c avr109 -P $(PORT) -b $(BAUD) \
	        -D -U flash:w:$(BUILD_DIR)/firmware.hex:i

clean:
	rm -rf $(BUILD_DIR)
