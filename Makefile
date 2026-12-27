# SPDX-License-Identifier: MIT
# Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors

IMAGE := kernel.elf

# MACHINES: virt, xlnx-zcu102, xilinx-zynq-a9, raspi3b
MACHINE=virt
CPU=cortex-a53
GIC_VERSION ?= 2

ifeq ($(GIC_VERSION),2)
GIC_SOURCE := drivers/gic_v2.c
else ifeq ($(GIC_VERSION),3)
GIC_SOURCE := drivers/gic_v3.c
else
$(error Unsupported GIC_VERSION '$(GIC_VERSION)': expected 2 or 3)
endif

CROSS = aarch64-linux-gnu
CC = ${CROSS}-gcc
LD = ${CROSS}-gcc
OBJDUMP = ${CROSS}-objdump
QEMU ?= qemu-system-aarch64
PYTHON ?= python3
QEMU_TIMEOUT ?= 15
HOST_CC ?= cc
HOST_CFLAGS ?= -Wall -Wextra -Werror -Iinclude -Ikernel

DEFINES = -DPRINTF_INCLUDE_CONFIG_H -DDEBUG -DGIC_VERSION=${GIC_VERSION}

ARCH_FLAGS = -mcpu=${CPU}+fp+simd -mabi=lp64 -mstrict-align \
	-mfix-cortex-a53-835769 -mfix-cortex-a53-843419

CFLAGS = ${DEFINES} ${ARCH_FLAGS} \
	-ffreestanding -nostdlib -nostartfiles \
	-Wall -Wextra \
	-g \
	-O0 \
	-Wno-int-to-pointer-cast \
	-Wno-unused-but-set-variable \
	-fdata-sections \
	-ffunction-sections \
	-MMD -MP

CPPFLAGS = ${CFLAGS} -fno-rtti -fno-exceptions

LFLAGS = -nostdlib -static -nostartfiles -no-pie \
	-mcpu=${CPU} \
	-ffreestanding \
	-g -O0 \
	-Xlinker --gc-sections \
	-Xlinker --build-id=none \
	-Xlinker --no-warn-rwx-segments \
	-T linker.ld

LIBS = -lgcc

INCLUDES = -Iinclude -Ikernel -Iarch/aarch64 -Idrivers -Iplatform/qemu_virt \
	-Ilib/printf -Iapp -I.

SRC_DIRS := app arch drivers kernel lib platform
BUILD_DIR=./build
CLANG_FORMAT ?= clang-format
CPPCHECK ?= cppcheck
CPPCHECK_FLAGS := --enable=warning,performance,portability --error-exitcode=1 \
	--suppress=missingIncludeSystem --suppress=preprocessorErrorDirective \
	--suppress=normalCheckLevelMaxBranches --quiet -DGIC_VERSION=2 \
	-Iinclude -Ikernel -Iarch/aarch64 -Idrivers -Iplatform/qemu_virt -Ilib/printf -Iapp

SRCS := $(shell find $(SRC_DIRS) -name "*.cpp" -or -name "*.c" -or -name "*.S")
SRCS := $(filter-out drivers/gic_v2.c drivers/gic_v3.c,$(SRCS)) $(GIC_SOURCE)
FORMAT_FILES := $(shell find $(SRC_DIRS) include -type f \( -name "*.c" -o -name "*.h" \) | sort)
HOST_TEST := $(BUILD_DIR)/host/test_task_queue
OBJS := $(SRCS:%=$(BUILD_DIR)/%.o)
DEPFILES := $(OBJS:.o=.d)


all: $(BUILD_DIR)/$(IMAGE)

$(BUILD_DIR)/$(IMAGE): $(OBJS) linker.ld | $(BUILD_DIR)
	${LD} ${LFLAGS} $(OBJS) ${LIBS} -o $@
	${OBJDUMP} -D $@ > $(BUILD_DIR)/kernel.list

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/%.S.o: %.S | $(BUILD_DIR)
	@mkdir -p $(dir $@)
	$(CC) ${CFLAGS} ${INCLUDES} -c $< -o $@

$(BUILD_DIR)/%.c.o: %.c | $(BUILD_DIR)
	@mkdir -p $(dir $@)
	$(CC) ${CFLAGS} ${INCLUDES} -c $< -o $@

$(BUILD_DIR)/%.cpp.o: %.cpp | $(BUILD_DIR)
	@mkdir -p $(dir $@)
	$(CC) ${CPPFLAGS} ${INCLUDES} -c $< -o $@

run:
	$(MAKE) $(BUILD_DIR)/$(IMAGE)
	$(QEMU) -machine ${MACHINE},gic-version=$(GIC_VERSION) -cpu ${CPU} -m 1G -serial stdio -nographic -nodefaults -kernel $(BUILD_DIR)/$(IMAGE)

test: test-host test-gic2 test-gic3 test-secure

test-host: $(HOST_TEST)
	$(HOST_TEST)

$(HOST_TEST): tests/test_task_queue.c kernel/task_queue.c kernel/task_queue.h include/task.h include/config.h | $(BUILD_DIR)
	@mkdir -p $(dir $@)
	$(HOST_CC) $(HOST_CFLAGS) tests/test_task_queue.c kernel/task_queue.c -o $@

test-gic2:
	$(MAKE) BUILD_DIR=build/gic2 GIC_VERSION=2
	ELF=build/gic2/kernel.elf GIC_VERSION=2 QEMU=$(QEMU) PYTHON=$(PYTHON) \
		QEMU_TIMEOUT=$(QEMU_TIMEOUT) ./tests/run_tests.sh

test-gic3:
	$(MAKE) BUILD_DIR=build/gic3 GIC_VERSION=3
	ELF=build/gic3/kernel.elf GIC_VERSION=3 QEMU=$(QEMU) PYTHON=$(PYTHON) \
		QEMU_TIMEOUT=$(QEMU_TIMEOUT) ./tests/run_tests.sh

# Boot from EL3 with TrustZone + EL2 (QEMU virt disables EL2 by default).
test-secure: test-gic3
	@if $(QEMU) -machine virt,help 2>/dev/null | grep -q 'virtualization=<bool>'; then \
		$(PYTHON) ./tests/test_qemu.py --elf build/gic3/kernel.elf --qemu $(QEMU) \
			--gic-version 3 --secure --timeout $(QEMU_TIMEOUT); \
	else \
		echo "test_secure: SKIP (QEMU lacks the virtualization machine property)"; \
	fi

debug:
	echo "Run: gdb-multiarch and target remote localhost:1234"
	$(MAKE) $(BUILD_DIR)/$(IMAGE)
	$(QEMU) -s -S -machine ${MACHINE},gic-version=$(GIC_VERSION) -cpu ${CPU} -m 1G -serial stdio -nographic -nodefaults -kernel $(BUILD_DIR)/$(IMAGE)

connect_debug:
	echo "Run target remote localhost:1234"
	gdb-multiarch $(BUILD_DIR)/$(IMAGE)

clean:
	rm -rf $(BUILD_DIR)/*

format:
	$(CLANG_FORMAT) -i $(FORMAT_FILES)

format-check:
	$(CLANG_FORMAT) --dry-run --Werror $(FORMAT_FILES)

cppcheck:
	$(CPPCHECK) $(CPPCHECK_FLAGS) $(SRC_DIRS)

asm-syntax: | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(INCLUDES) -x assembler-with-cpp -c arch/aarch64/boot.S -o $(BUILD_DIR)/.asmcheck_boot.o
	$(CC) $(CFLAGS) $(INCLUDES) -x assembler-with-cpp -c arch/aarch64/crt0.S -o $(BUILD_DIR)/.asmcheck_crt0.o
	$(CC) $(CFLAGS) $(INCLUDES) -x assembler-with-cpp -c arch/aarch64/asm_vectors.S -o $(BUILD_DIR)/.asmcheck_vectors.o
	$(CC) $(CFLAGS) $(INCLUDES) -x assembler-with-cpp -c arch/aarch64/portASM.S -o $(BUILD_DIR)/.asmcheck_port.o
	@rm -f $(BUILD_DIR)/.asmcheck_*.o

docs:
	doxygen Doxyfile

lint: format-check cppcheck asm-syntax

.PHONY: all run test test-host test-gic2 test-gic3 test-secure debug connect_debug clean format \
	format-check cppcheck asm-syntax docs lint

-include $(DEPFILES)
