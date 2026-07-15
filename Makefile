#
# FreeRTOS Timeline Scheduler
# SPDX-License-Identifier: MIT
#

KERNEL_DIR := FreeRTOS-Kernel
PORT_DIR := $(KERNEL_DIR)/portable/GCC/ARM_CM3
OUTPUT_DIR := Output

TARGET_NAME := timeline_scheduler_demo
ELF := $(OUTPUT_DIR)/$(TARGET_NAME).elf
MAP := $(OUTPUT_DIR)/$(TARGET_NAME).map
QEMU_TIMEOUT ?= 5s

CC := arm-none-eabi-gcc
LD := arm-none-eabi-gcc
SIZE := arm-none-eabi-size

MACHINE := mps2-an385
CPU := cortex-m3

INCLUDES := -Iinclude -I$(KERNEL_DIR)/include -I$(PORT_DIR) -Iexamples
VPATH += src examples $(KERNEL_DIR) $(PORT_DIR) $(KERNEL_DIR)/portable/MemMang

CFLAGS := $(INCLUDES)
CFLAGS += -ffreestanding -mcpu=$(CPU) -mthumb
CFLAGS += -Wall -Wextra -Wshadow -g3 -Os
CFLAGS += -ffunction-sections -fdata-sections
CFLAGS += -DTIMELINE_USE_UART

LDFLAGS := -T examples/mps2_m3.ld
LDFLAGS += -nostartfiles
LDFLAGS += -Xlinker -Map=$(MAP) -Xlinker --gc-sections
LDFLAGS += -mcpu=$(CPU) -mthumb

SOURCE_FILES := \
	src/timeline_scheduler.c \
	src/task_management.c \
	src/time_base.c \
	examples/main.c \
	examples/startup.c \
	examples/uart.c \
	$(KERNEL_DIR)/tasks.c \
	$(KERNEL_DIR)/queue.c \
	$(KERNEL_DIR)/list.c \
	$(KERNEL_DIR)/portable/MemMang/heap_4.c \
	$(PORT_DIR)/port.c

OBJS := $(notdir $(SOURCE_FILES:.c=.o))
OBJS_OUTPUT := $(OBJS:%=$(OUTPUT_DIR)/%)

all: $(ELF)

$(OUTPUT_DIR):
	mkdir -p $(OUTPUT_DIR)

$(OUTPUT_DIR)/%.o: %.c Makefile | $(OUTPUT_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(ELF): $(OBJS_OUTPUT) examples/mps2_m3.ld Makefile
	$(LD) $(LDFLAGS) $(OBJS_OUTPUT) -o $(ELF)
	$(SIZE) $(ELF)

qemu_start: $(ELF)
	qemu-system-arm -machine $(MACHINE) -cpu $(CPU) -kernel $(ELF) -monitor none -nographic -serial stdio

regression: CFLAGS += -DTIMELINE_RUN_REGRESSION_TESTS
regression: clean $(ELF)

qemu_regression: regression
	qemu-system-arm -machine $(MACHINE) -cpu $(CPU) -kernel $(ELF) -monitor none -nographic -serial stdio

qemu_regression_once: regression
	timeout --foreground $(QEMU_TIMEOUT) qemu-system-arm -machine $(MACHINE) -cpu $(CPU) -kernel $(ELF) -monitor none -nographic -serial stdio; status=$$?; test $$status -eq 0 -o $$status -eq 124

qemu_debug: $(ELF)
	qemu-system-arm -machine $(MACHINE) -cpu $(CPU) -kernel $(ELF) -monitor none -nographic -serial stdio -s -S

clean:
	rm -rf $(OUTPUT_DIR)
