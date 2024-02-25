# Test commands.
#	make run
#	Ctrl-A X (Exit)


IMAGE := kernel.elf

# MACHINES: virt, xlnx-zcu102, xilinx-zynq-a9, raspi3b
MACHINE=virt
CPU=cortex-a53

CROSS = aarch64-linux-gnu
CC = ${CROSS}-gcc
AS = ${CROSS}-as
LD = ${CROSS}-ld
OBJDUMP = ${CROSS}-objdump
CFLAGS =  -mcpu=${CPU} -Wall -Wextra -g -ffunction-sections -fdata-sections -fPIC -MMD -MP -DPRINTF_INCLUDE_CONFIG_H
LFLAGS = -T linker.ld -N -L/usr/lib/gcc-cross/aarch64-linux-gnu/12 -lgcc

INCLUDES = -I. -I/usr/lib/gcc-cross/aarch64-linux-gnu/12/include

ASM_FLAGS = -mcpu=${CPU} -g -DPRINTF_INCLUDE_CONFIG_H

SRC_DIR=.
BUILD_DIR=./build

SRCS := $(shell find $(SRC_DIR) -name "*.cpp" -or -name "*.c" -or -name "*.S")
OBJS := $(SRCS:%=$(BUILD_DIR)/%.o)


all: $(BUILD_DIR)/$(IMAGE) MAKE_BUILD_DIR

.PHONY: MAKE_BUILD_DIR

MAKE_BUILD_DIR:
	mkdir -p $(BUILD_DIR)

.PHONY: $(BUILD_DIR)/$(IMAGE)

$(BUILD_DIR)/$(IMAGE): $(OBJS)
	${LD} ${LFLAGS} $^ -o $@
	${OBJDUMP} -D $@ > $(BUILD_DIR)/kernel.list

$(BUILD_DIR)/%.S.o: %.S
	# ${AS} ${ASM_FLAGS} -c $< -o $@
	$(CC) ${CFLAGS} ${INCLUDES} -c $< -o $@			# for include header file in assembly

$(BUILD_DIR)/%.c.o: %.c
	$(CC) ${CFLAGS} ${INCLUDES} -c $< -o $@

run:
	$(MAKE) $(BUILD_DIR)/$(IMAGE)
	qemu-system-aarch64 -machine ${MACHINE} -cpu ${CPU} -m 1G -serial stdio -nographic -nodefaults -kernel $(BUILD_DIR)/$(IMAGE)

debug:
	echo "Run: gdb-multiarch and target remote localhost:1234"
	$(MAKE) $(BUILD_DIR)/$(IMAGE)
	qemu-system-aarch64 -s -S -machine ${MACHINE} -cpu ${CPU} -m 1G -serial stdio -nographic -nodefaults -kernel $(BUILD_DIR)/$(IMAGE)

connect_debug:
	echo "Run target remote localhost:1234"
	gdb-multiarch $(BUILD_DIR)/$(IMAGE)

gen_tags:
	./gen_tags.sh

clean_tags:
	rm -rf tags cscope*

clean:
	rm -f $(BUILD_DIR)/*

.PHONY: run gen_tags clean_tags clean
