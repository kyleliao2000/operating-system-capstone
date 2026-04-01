# 工具鏈
CC = aarch64-linux-gnu-gcc
LD = aarch64-linux-gnu-ld
OBJCOPY = aarch64-linux-gnu-objcopy

GCC_INCLUDE_DIR := $(shell $(CC) -print-file-name=include)

# User Program 的編譯參數
CFLAGS = -Wall -O0 -g -ffreestanding -nostdinc -nostdlib -mcpu=cortex-a53+nosimd -I. -I$(GCC_INCLUDE_DIR)

# 定義 Build 目錄 (相對於 user/)
BUILD_DIR = build

# ---------------------------------------------
# 定義共用物件與目標程式
# ---------------------------------------------

# 共用物件：所有 User Program 都需要連結這三個檔案
# 注意：start.o 必須放第一個 (Entry Point)
LIB_SRC_OBJS = start.o syscall.o user_lib.o get_sp.o

# 加上 Build 目錄前綴
LIB_OBJS = $(addprefix $(BUILD_DIR)/, $(LIB_SRC_OBJS))

# 應用程式列表：你想編譯哪些程式，就加在這裡
APPS = user_test arg_test shell fork_test kill_test signal_test

# 自動生成目標檔名列表：user_test.img arg_test.img shell.img
# $(APPS:=.img) 是 Make 的語法，意思是把 APPS 裡的每個字後面加上 .img
APP_IMGS = $(APPS:=.img)

# 預設目標：編譯所有 .img
all: $(APP_IMGS)

# ---------------------------------------------
# 編譯規則 (.c/.S -> .o)
# ---------------------------------------------

# 編譯 C 檔案到 build/
$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

# 編譯 S 檔案到 build/
$(BUILD_DIR)/%.o: %.S
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

# ---------------------------------------------
# 通用連結規則
# ---------------------------------------------

# 規則：任何一個 .elf 檔案，都依賴於對應的 .o 檔 + 共用的 LIB_OBJS
# 例如：shell.elf 依賴於 shell.o start.o syscall.o user_lib.o
%.elf: $(BUILD_DIR)/%.o $(LIB_OBJS)
	$(LD) -Ttext=0x10000000 -o $@ $(LIB_OBJS) $<
	@echo "Linked $@"

# 解釋：
# $(LIB_OBJS) : 展開為 start.o syscall.o user_lib.o (start.o 在最前面)
# $<          : 代表第一個依賴項目 (這裡是 %.o，例如 shell.o)
# 這樣連結出來的順序就是：start.o syscall.o user_lib.o shell.o
# 確保了 start.o 永遠在 Binary 的最開頭。

# ---------------------------------------------
# 通用二進位轉換規則
# ---------------------------------------------
%.img: %.elf
	$(OBJCOPY) -O binary $< $@
	@echo "Generated $@"

# 清除規則
clean:
	rm -rf $(BUILD_DIR) *.elf *.img
