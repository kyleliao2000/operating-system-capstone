# 工具鏈定義
CC = aarch64-linux-gnu-gcc
LD = aarch64-linux-gnu-ld
OBJCOPY = aarch64-linux-gnu-objcopy

# 定義 Build 輸出目錄
BUILD_DIR = build

# 編譯參數
# -Iinclude: 假設你的 .h 檔還是集中在 include/ 資料夾
CFLAGS = -Wall -O0 -g -ffreestanding -nostdinc -nostdlib -mcpu=cortex-a53+nosimd -Iinclude

HEADERS = $(wildcard include/*.h)

# --------------------------------------------------------
# 1. 來源檔案定義 (依據目錄結構分離)
# --------------------------------------------------------

# [Common Libs]
# 放: uart.c, utils.c, alloc.c, task.c, power.c, utils_s.S
# 這些是 Bootloader 和 Kernel 都要用的
LIB_COMMON_C = $(wildcard lib/common/*.c)
LIB_COMMON_S = $(wildcard lib/common/*.S)
# 將 .c/.S 換成 .o，並加上 build/ 前綴
LIB_COMMON_OBJS = $(patsubst %.c, $(BUILD_DIR)/%.o, $(LIB_COMMON_C)) \
                  $(patsubst %.S, $(BUILD_DIR)/%.o, $(LIB_COMMON_S))

# [Kernel-only Libs]
# 放: buddy.c, slab.c, thread.c, switch.S, cpio.c, dtb.c, timer.c, mailbox.c
# 這些只有 Kernel 需要，Bootloader 碰到會連結錯誤
LIB_KERNEL_C = $(wildcard lib/kernel/*.c)
LIB_KERNEL_S = $(wildcard lib/kernel/*.S)
LIB_KERNEL_OBJS = $(patsubst %.c, $(BUILD_DIR)/%.o, $(LIB_KERNEL_C)) \
                  $(patsubst %.S, $(BUILD_DIR)/%.o, $(LIB_KERNEL_S))

# --------------------------------------------------------
# 2. 物件檔組合
# --------------------------------------------------------

# [Bootloader 目標物件]
# 只包含 Bootloader 程式碼 + Common Libs
# 這裡 "自然" 剔除了 Kernel Libs，不需要 filter-out
BOOT_SRCS_S = bootloader/start.S
BOOT_SRCS_C = bootloader/main.c
BOOT_OBJS = $(patsubst %.S, $(BUILD_DIR)/%.o, $(BOOT_SRCS_S)) \
            $(patsubst %.c, $(BUILD_DIR)/%.o, $(BOOT_SRCS_C)) \
            $(LIB_COMMON_OBJS)

# [Kernel 目標物件]
# 包含 Kernel 程式碼 + Common Libs + Kernel Libs
KERNEL_SRCS_S = kernel/start.S kernel/entry.S
KERNEL_SRCS_C = kernel/main.c kernel/exception.c
KERNEL_OBJS = $(patsubst %.S, $(BUILD_DIR)/%.o, $(KERNEL_SRCS_S)) \
              $(patsubst %.c, $(BUILD_DIR)/%.o, $(KERNEL_SRCS_C)) \
              $(LIB_COMMON_OBJS) $(LIB_KERNEL_OBJS)

# --------------------------------------------------------
# 3. 目標規則
# --------------------------------------------------------

all: bootloader.img kernel8.img user_program

# --- Bootloader ---
bootloader.img: bootloader.elf
	$(OBJCOPY) -O binary bootloader.elf bootloader.img

bootloader.elf: $(BOOT_OBJS) bootloader/linker.ld
	$(LD) -T bootloader/linker.ld -o bootloader.elf $(BOOT_OBJS)

# --- Kernel ---
kernel8.img: kernel8.elf
	$(OBJCOPY) -O binary kernel8.elf kernel8.img

kernel8.elf: $(KERNEL_OBJS) kernel/linker.ld
	$(LD) -T kernel/linker.ld -o kernel8.elf $(KERNEL_OBJS)

# --- 通用編譯規則 ---
# Make 會自動處理子目錄的路徑 (例如 lib/common/uart.o 來自 lib/common/uart.c)

# 編譯 C 檔案
$(BUILD_DIR)/%.o: %.c $(HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# 編譯 Assembly 檔案
$(BUILD_DIR)/%.o: %.S $(HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# --- User Program ---

# 宣告 user_program 是一個假目標 (Phony Target)
# 這樣就算目錄下剛好有個檔案叫 user_program，Make 也不會搞混，每次都會強制執行
.PHONY: user_program

user_program:
	$(MAKE) -C user
	mkdir -p rootfs
	cp user/*.img rootfs/
	cp external/syscall.img rootfs/
	cd rootfs && find . | cpio -o -H newc > ../initramfs.cpio

run:
	qemu-system-aarch64 -M raspi3b -kernel kernel8.img -display none -serial null -serial stdio -initrd initramfs.cpio -dtb bcm2710-rpi-3-b-plus.dtb

run-debug:
	qemu-system-aarch64 -M raspi3b -kernel kernel8.img -display default -serial null -serial stdio -initrd initramfs.cpio -dtb bcm2710-rpi-3-b-plus.dtb -S -s

run-display:
	qemu-system-aarch64 -M raspi3b -kernel kernel8.img -display default -serial null -serial stdio -initrd initramfs.cpio -dtb bcm2710-rpi-3-b-plus.dtb

clean:
	rm -rf $(BUILD_DIR) *.img *.elf rootfs initramfs.cpio
	$(MAKE) -C user clean