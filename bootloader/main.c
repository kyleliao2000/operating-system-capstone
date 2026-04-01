#include "uart.h"

// 定義新的 Kernel 要被載入到哪裡 (主舞台)
#define KERNEL_LOAD_ADDR 0x80000

void load_kernel(void *dtb_addr) {
    uart_puts("Waiting for kernel size...\r\n");

    // 1. 讀取 Kernel 大小 (4 bytes)
    // 我們約定電腦端會先送 4 個 bytes 代表檔案大小 (Little Endian)
    int size = 0;
    char *size_ptr = (char *)&size; // 用字元指標指向整數變數，方便一個 byte 一個 byte 填入
    
    for(int i = 0; i < 4; i++) {
        size_ptr[i] = uart_getc(); // 讀取 1 byte
    }

    uart_puts("Kernel Size: ");
    uart_hex(size); // 印出大小確認 (還沒實作 uart_dec，先用 hex)
    uart_puts(" bytes. \r\nStart loading kernel...\r\n");

    // 2. 準備寫入記憶體的指標
    // 將 0x80000 轉型為字元指標，這樣我們就可以像操作陣列一樣寫入記憶體
    char *kernel_addr = (char *)KERNEL_LOAD_ADDR;

    // 3. 讀取 Kernel 內容 (Raw Data)
    for(int i = 0; i < size; i++) {
        char c = uart_getc(); // 從 UART 讀取 1 byte
        kernel_addr[i] = c;   // 寫入到記憶體對應位置 (0x80000 + i)
    }

    uart_puts("Kernel loaded! Jumping to 0x80000...\r\n");

    uart_flush();

    // 定義一個函式指標，指向 0x80000
    // 參數: void* (會被放入 x0)
    // 回傳: void
    void (*kernel_entry)(void *) = (void (*)(void *))KERNEL_LOAD_ADDR;

    // 呼叫它！
    // 編譯器會自動生成：
    // mov x0, dtb_addr
    // br 0x80000
    kernel_entry(dtb_addr);
}

// 這是你的 Bootloader 主程式
void main(void *dtb_addr) {
    uart_init(); // 初始化 UART，這一步絕對不能少

    uart_puts("\r\n--- RPi3 UART Bootloader ---\r\n");

    uart_puts("DTB Address from GPU: 0x");
    uart_hex((unsigned long)dtb_addr);
    uart_puts("\r\n");
    
    load_kernel(dtb_addr); // 開始載入流程

    // 理論上程式不會執行到這裡，因為已經跳轉了
    while(1); 
}