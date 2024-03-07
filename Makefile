IMAGE := kernel.elf

# MACHINES: virt, xlnx-zcu102, xilinx-zynq-a9, raspi3b
MACHINE=virt
CPU=cortex-a53

CROSS = aarch64-linux-gnu
CC = ${CROSS}-g++
LD = ${CROSS}-g++
OBJDUMP = ${CROSS}-objdump

DEFINES = -DPRINTF_INCLUDE_CONFIG_H -DDEBUG

CFLAGS = ${DEFINES} \
	-mcpu=cortex-a53+fp+simd \
	-mabi=lp64 \
	-mstrict-align \
	-mfix-cortex-a53-835769 \
	-mfix-cortex-a53-843419 \
	-Wall \
	-g \
	-O0 \
	-Wno-int-to-pointer-cast \
	-Wno-unused-but-set-variable \
	-fdata-sections \
	-ffunction-sections

LFLAGS = \
	-L/usr/lib/gcc-cross/aarch64-linux-gnu/12 \
	-Wl,--gc-sections \
	-Wl,--build-id=none \
	-lstdc++ \
	-lgcc \
	-lgcc_s \
	-lm \
	-lc \
	-mcpu=${CPU} \
	-T linker.ld


CPPFLAGS = -g -O0 -gdwarf-2 -mcpu=${CPU} -Wall -Wextra -march=armv8-a -static -fno-rtti -fno-exceptions -ffunction-sections -fdata-sections ${DEFINES}

#LFLAGS = -nostartfiles -ffreestanding -mthumb -mcpu=${CPU} -Wall -Wextra -g -O0 -ffunction-sections -fdata-sections -MMD -MP -Xlinker --gc-sections -T linker.ld -L/usr/lib/gcc-cross/aarch64-linux-gnu/12
INCLUDES = -I. -I/usr/include/newlib -I/usr/include/newlib/c++/12.2.1 -I/usr/include/newlib/c++/12.2.1/arm-none-eabi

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
	$(CC) ${CFLAGS} ${INCLUDES} -c $< -o $@			# for include header file in assembly

$(BUILD_DIR)/%.c.o: %.c
	$(CC) ${CFLAGS} ${INCLUDES} -c $< -o $@

$(BUILD_DIR)/%.cpp.o: %.cpp
	$(CC) ${CPPFLAGS} ${INCLUDES} -c $< -o $@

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

clean:
	rm -f $(BUILD_DIR)/*

.PHONY: run clean
