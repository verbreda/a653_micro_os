IMAGE := kernel.elf

# MACHINES: virt, xlnx-zcu102, xilinx-zynq-a9, raspi3b
MACHINE=virt
CPU=cortex-a53

CROSS = aarch64-linux-gnu
CC = ${CROSS}-gcc
LD = ${CROSS}-gcc
OBJDUMP = ${CROSS}-objdump
QEMU ?= qemu-system-aarch64
PYTHON ?= python3

DEFINES = -DPRINTF_INCLUDE_CONFIG_H -DDEBUG

ARCH_FLAGS = -mcpu=${CPU}+fp+simd -mabi=lp64 -mstrict-align \
	-mfix-cortex-a53-835769 -mfix-cortex-a53-843419

CFLAGS = ${DEFINES} ${ARCH_FLAGS} \
	-ffreestanding -nostdlib -nostartfiles \
	-Wall \
	-g \
	-O0 \
	-Wno-int-to-pointer-cast \
	-Wno-unused-but-set-variable \
	-fdata-sections \
	-ffunction-sections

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

INCLUDES = -I.

SRC_DIR=.
BUILD_DIR=./build

SRCS := $(shell find $(SRC_DIR) -name "*.cpp" -or -name "*.c" -or -name "*.S")
OBJS := $(SRCS:%=$(BUILD_DIR)/%.o)


all: $(BUILD_DIR)/$(IMAGE)

$(BUILD_DIR)/$(IMAGE): $(OBJS) | $(BUILD_DIR)
	${LD} ${LFLAGS} $^ ${LIBS} -o $@
	${OBJDUMP} -D $@ > $(BUILD_DIR)/kernel.list

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/%.S.o: %.S | $(BUILD_DIR)
	$(CC) ${CFLAGS} ${INCLUDES} -c $< -o $@

$(BUILD_DIR)/%.c.o: %.c | $(BUILD_DIR)
	$(CC) ${CFLAGS} ${INCLUDES} -c $< -o $@

$(BUILD_DIR)/%.cpp.o: %.cpp | $(BUILD_DIR)
	$(CC) ${CPPFLAGS} ${INCLUDES} -c $< -o $@

run:
	$(MAKE) $(BUILD_DIR)/$(IMAGE)
	$(QEMU) -machine ${MACHINE} -cpu ${CPU} -m 1G -serial stdio -nographic -nodefaults -kernel $(BUILD_DIR)/$(IMAGE)

test: $(BUILD_DIR)/$(IMAGE)
	ELF=$(BUILD_DIR)/$(IMAGE) QEMU=$(QEMU) PYTHON=$(PYTHON) ./tests/run_tests.sh

debug:
	echo "Run: gdb-multiarch and target remote localhost:1234"
	$(MAKE) $(BUILD_DIR)/$(IMAGE)
	$(QEMU) -s -S -machine ${MACHINE} -cpu ${CPU} -m 1G -serial stdio -nographic -nodefaults -kernel $(BUILD_DIR)/$(IMAGE)

connect_debug:
	echo "Run target remote localhost:1234"
	gdb-multiarch $(BUILD_DIR)/$(IMAGE)

clean:
	rm -f $(BUILD_DIR)/*

.PHONY: all run test debug connect_debug clean
