CROSS_PREFIX ?= arm-none-eabi-
CC      := $(CROSS_PREFIX)gcc
OBJCOPY := $(CROSS_PREFIX)objcopy
OBJDUMP := $(CROSS_PREFIX)objdump
SIZE    := $(CROSS_PREFIX)size

ROOT_DIR := ../..
CMSIS_DIR := $(ROOT_DIR)/IP/arm_m0/software/cmsis
COMMON_DIR := $(ROOT_DIR)/IP/arm_m0/software/common
DEVICE_DIR := $(CMSIS_DIR)/Device/ARM/CMSDK_CM0
CORE_DIR := $(CMSIS_DIR)/CMSIS/Include
BUILD_DIR := build
QUARTUS_DIR := $(ROOT_DIR)/fpga/quartus

TARGET := cortexm0_bench
ROM_HEX := $(BUILD_DIR)/firmware_rom.hex
MIF := $(BUILD_DIR)/firmware.mif

CFLAGS := -mcpu=cortex-m0 -mthumb
CFLAGS += -O3 -g3
CFLAGS += -ffreestanding
CFLAGS += -ffunction-sections -fdata-sections
CFLAGS += -Wall -Wextra
CFLAGS += -I$(DEVICE_DIR)/Include
CFLAGS += -I$(CORE_DIR)
CFLAGS += -I$(COMMON_DIR)/retarget
CFLAGS += -I$(COMMON_DIR)/fpga_defs
CFLAGS += -Iinclude
CFLAGS += -D__STACK_SIZE=0x400
CFLAGS += -D__HEAP_SIZE=0x400

LDFLAGS := -Tlinker.ld
LDFLAGS += -L$(COMMON_DIR)/scripts
LDFLAGS += -nostdlib
LDFLAGS += -Wl,--gc-sections
LDFLAGS += -Wl,-Map,$(BUILD_DIR)/$(TARGET).map
LDFLAGS += -lgcc

MAIN_OBJ := $(BUILD_DIR)/main.o
SYSTEM_OBJ := $(BUILD_DIR)/system_CMSDK_CM0.o
UART_OBJ := $(BUILD_DIR)/uart_stdout.o
STARTUP_OBJ := $(BUILD_DIR)/startup_CMSDK_CM0.o
OBJS := $(MAIN_OBJ) $(SYSTEM_OBJ) $(UART_OBJ) $(STARTUP_OBJ)

.PHONY: all clean mif install-images

all: $(BUILD_DIR)/$(TARGET).elf $(BUILD_DIR)/$(TARGET).bin $(BUILD_DIR)/$(TARGET).hex $(BUILD_DIR)/$(TARGET).lst $(ROM_HEX)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/$(TARGET).elf: $(OBJS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(OBJS) $(LDFLAGS) -o $@
	$(SIZE) $@

$(BUILD_DIR)/$(TARGET).bin: $(BUILD_DIR)/$(TARGET).elf
	$(OBJCOPY) -O binary $< $@

$(BUILD_DIR)/$(TARGET).hex: $(BUILD_DIR)/$(TARGET).elf
	$(OBJCOPY) -O ihex $< $@

$(BUILD_DIR)/$(TARGET).lst: $(BUILD_DIR)/$(TARGET).elf
	$(OBJDUMP) -d -S $< > $@

$(ROM_HEX): $(BUILD_DIR)/$(TARGET).elf
	$(OBJCOPY) -O verilog $< $@

$(MIF): $(ROM_HEX) hex2mif.py
	python3 hex2mif.py $(ROM_HEX) $@ --split-bytes

$(MAIN_OBJ): main.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(SYSTEM_OBJ): $(DEVICE_DIR)/Source/system_CMSDK_CM0.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(UART_OBJ): $(COMMON_DIR)/retarget/uart_stdout.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(STARTUP_OBJ): $(DEVICE_DIR)/Source/GCC/startup_CMSDK_CM0.s | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

mif: $(MIF)

install-images: all mif
	cp $(ROM_HEX) $(QUARTUS_DIR)/firmware_rom.hex
	cp $(MIF) $(QUARTUS_DIR)/firmware.mif
	cp $(BUILD_DIR)/firmware0.mif $(QUARTUS_DIR)/firmware0.mif
	cp $(BUILD_DIR)/firmware1.mif $(QUARTUS_DIR)/firmware1.mif
	cp $(BUILD_DIR)/firmware2.mif $(QUARTUS_DIR)/firmware2.mif
	cp $(BUILD_DIR)/firmware3.mif $(QUARTUS_DIR)/firmware3.mif

clean:
	rm -rf $(BUILD_DIR)
