#include "uart.h"
#include "utils.h"
#include "irq.h"
#include "base.h"
#include "task.h"
#include "lock.h"

// [新增] 弱符號定義 (Weak Symbol)
// 魔法在這裡：
// 1. 當編譯 Kernel 時，Linker 會找到 thread.c 裡真的 schedule()，所以會用真的。
// 2. 當編譯 Bootloader 時，Linker 找不到真的，就會用這個空的 (避免報錯)。
void __attribute__((weak)) schedule() {
    // Bootloader 沒有多工，這裡什麼都不做，直接返回 (變成 Busy Waiting)
}

// GPIO 相關暫存器
#define GPFSEL1         (MMIO_BASE + 0x00200004)
#define GPPUD           (MMIO_BASE + 0x00200094)
#define GPPUDCLK0       (MMIO_BASE + 0x00200098)

// Mini UART 相關暫存器
#define AUX_ENABLES     (MMIO_BASE + 0x00215004)
#define AUX_MU_IO_REG   (MMIO_BASE + 0x00215040)
#define AUX_MU_IER_REG  (MMIO_BASE + 0x00215044)
#define AUX_MU_IIR_REG  (MMIO_BASE + 0x00215048)
#define AUX_MU_LCR_REG  (MMIO_BASE + 0x0021504C)
#define AUX_MU_MCR_REG  (MMIO_BASE + 0x00215050)
#define AUX_MU_LSR_REG  (MMIO_BASE + 0x00215054)
#define AUX_MU_CNTL_REG (MMIO_BASE + 0x00215060)
#define AUX_MU_BAUD     (MMIO_BASE + 0x00215068)

// AUX_MU_IER_REG bits
#define UART_IER_RX_ENABLE   1  // Enable Receive Interrupt
#define UART_IER_TX_ENABLE   2  // Enable Transmit Interrupt

#define UART_BUFFER_SIZE 2048

// RX Buffer (接收緩衝區)
char rx_buffer[UART_BUFFER_SIZE];
volatile int rx_head = 0;
volatile int rx_tail = 0;

// TX Buffer (傳送緩衝區)
char tx_buffer[UART_BUFFER_SIZE];
volatile int tx_head = 0;
volatile int tx_tail = 0;

void uart_init();
void uart_putc(char c);
void uart_putc_async(char c);
char uart_getc();
char uart_getc_async();
void uart_puts(char *s);
void uart_puts_async(char *str);
int compare_str(char *s1, char *s2);
int compare_str_len(char *s1, char *s2, int n);
void uart_read_line(char *buffer);
void uart_read_line_async(char *buffer);
void uart_hex(uint32_t d);
void uart_hex_async(uint32_t d);
void uart_hex_64(uint64_t d);
void uart_hex_64_async(uint64_t d);
void uart_dec(uint64_t n);
void uart_dec_async(uint64_t n);
void uart_ptr(uint64_t n);
void uart_flush();
void uart_enable_interrupt();
void uart_disable_interrupt();
void uart_enable_rx_interrupt();
void uart_disable_rx_interrupt();
void uart_enable_tx_interrupt();
void uart_disable_tx_interrupt();
void uart_rx_task(void *arg);
void uart_handler();

void uart_init() {
    /* --- GPIO 設定 --- */
    // 將 GPIO 14, 15 設定為 ALT5 (Mini UART 模式)
    // GPIO 14 位於 GPFSEL1 的 bit 12-14
    // GPIO 15 位於 GPFSEL1 的 bit 15-17
    // 清除 bit 12-17，然後將 GPIO 14, 15 設為 010 (ALT5)
    unsigned int selector = get32(GPFSEL1);
    selector &= ~((7 << 12) | (7 << 15)); // 清除
    selector |= (2 << 12) | (2 << 15);    // 設定 ALT5
    put32(GPFSEL1, selector);

    // 停用上下拉電阻 (GPPUD 握手流程)
    put32(GPPUD, 0); // 0: Disable
    delay(150);

    put32(GPPUDCLK0, (1 << 14) | (1 << 15)); // 套用到 Pin 14, 15
    delay(150);

    put32(GPPUDCLK0, 0); // 清除時鐘訊號

    /* --- Mini UART 初始化 --- */
    unsigned int aux_en = get32(AUX_ENABLES);
    put32(AUX_ENABLES, aux_en | 1);   // 1. 啟用 Mini UART
    put32(AUX_MU_CNTL_REG, 0);        // 2. 暫時關閉收發功能
    put32(AUX_MU_IER_REG, 0);         // 3. 停用中斷
    put32(AUX_MU_LCR_REG, 3);         // 4. 設定為 8-bit 模式
    put32(AUX_MU_MCR_REG, 0);         // 5. 停用流控
    put32(AUX_MU_BAUD, 270);          // 6. 設定 Baud rate 為 115200 (系統時鐘 250MHz)
    put32(AUX_MU_IIR_REG, 6);         // 7. 清除 FIFO
    put32(AUX_MU_CNTL_REG, 3);        // 8. 正式啟用傳送器與接收器
}

// 傳送一個字元
void uart_putc(char c) {
    // 等待 Transmitter empty (LSR 第 5 bit)
    // 只要 FIFO 還有一個位子，就可以寫入資料了
    while (!(get32(AUX_MU_LSR_REG) & 0x20));
    put32(AUX_MU_IO_REG, c);

    // [debug] 稍微延遲一下，讓硬體喘口氣
    volatile int i = 0;
    for(i=0; i<1000; i++);
}

// 非同步寫入 (把資料放進 Buffer) (lab5 之前)
// void uart_putc_async(char c) {
//     int next_head = (tx_head + 1) % UART_BUFFER_SIZE;
//     unsigned long daif;

//     // 進入無窮迴圈，確保每次檢查時都是安全的
//     while (1) {
//         // 先上鎖 (關閉中斷)
//         asm volatile("mrs %0, daif" : "=r"(daif));
//         asm volatile("msr daifset, #0xf");

//         // 在上鎖的安全環境下檢查條件
//         if (next_head != tx_tail) {
//             // 有空間！
//             // 這邊 "不解鎖" 直接 break 出去，帶著鎖進入寫入階段
//             break; 
//         }

//         // Buffer 滿了！
//         // 我們不能帶著鎖睡覺，否則 TX 中斷永遠進不來
//         // 所以必須先解鎖，然後去睡覺
//         asm volatile("msr daif, %0" :: "r"(daif)); 
//         asm volatile("wfe"); // 睡覺，等 TX 中斷發生
        
//         // 醒來後，迴圈會繞回最上面，重新上鎖並檢查
//     }

//     // --- 進入這裡時，中斷一定是關閉的，且保證絕對有空間 ---

//     // 寫入資料
//     tx_buffer[tx_head] = c;
//     tx_head = next_head;

//     // 開啟 TX 中斷 (告訴硬體有貨了)
//     uart_enable_tx_interrupt();

//     // 恢復原本的中斷狀態
//     asm volatile("msr daif, %0" :: "r"(daif));
// }

// 非同步寫入 (把資料放進 Buffer) (lab5 之後)
void uart_putc_async(char c) {
    unsigned long current_daif;
    // 讀取當前的中斷狀態
    asm volatile("mrs %0, daif" : "=r"(current_daif));

    // 檢查 I bit (IRQ mask, 第 7 bit)
    // 如果是 1，代表中斷是關閉的 (例如 Boot 階段或 Critical Section)
    if (current_daif & 0x80) {
        // [安全退化機制] 直接使用 SYNC 輸出，避免 Buffer 死鎖
        while (!(get32(AUX_MU_LSR_REG) & 0x20));
        put32(AUX_MU_IO_REG, c);
        return;
    }

    // --- 以下為中斷開啟時的 ASYNC 邏輯 ---
    uint64_t flags;
    int next_head;

    while (1) {
        flags = lock_irq(); // 上鎖
        // 每次醒來重新取得鎖之後，都要重新計算 next_head
        next_head = (tx_head + 1) % UART_BUFFER_SIZE;

        if (next_head != tx_tail) {
            break; 
        }

        unlock_irq(flags); // 解鎖
        asm volatile("wfe"); // 等待硬體清空
        schedule(); 
    }

    tx_buffer[tx_head] = c;
    tx_head = next_head;
    uart_enable_tx_interrupt();

    unlock_irq(flags); // 恢復狀態
}

// 接收一個字元
char uart_getc() {
    // 等待 Data ready (LSR 第 0 bit)
    while (!(get32(AUX_MU_LSR_REG) & 0x01));
    return (char)(get32(AUX_MU_IO_REG) & 0xFF);
}

// 非同步讀取 (從 Buffer 拿資料) (lab5 之前)
// char uart_getc_async() {
//     while (rx_head == rx_tail) {
//         // 如果 Buffer 是空的，直接讓 CPU 睡覺！(Wait For Interrupt)
//         asm volatile("wfe"); 
//     }
    
//     // 被中斷喚醒，發現 rx_head 改變了，把資料拿走
//     char c = rx_buffer[rx_tail++];
//     rx_tail %= UART_BUFFER_SIZE;
//     return c;
// }

// 非同步讀取 (從 Buffer 拿資料) (lab5 之後)
char uart_getc_async() {
    unsigned long current_daif;
    asm volatile("mrs %0, daif" : "=r"(current_daif));

    // 如果中斷關閉，退化為 SYNC 讀取
    if (current_daif & 0x80) {
        while (!(get32(AUX_MU_LSR_REG) & 0x01));
        return (char)(get32(AUX_MU_IO_REG) & 0xFF);
    }

    // --- ASYNC 讀取邏輯 ---
    uint64_t flags;
    while (1) {
        flags = lock_irq();

        if (rx_head != rx_tail) {
            break; 
        }

        unlock_irq(flags);
        asm volatile("wfe");
        schedule(); 
    }

    char c = rx_buffer[rx_tail++];
    rx_tail %= UART_BUFFER_SIZE;
    unlock_irq(flags);

    return c;
}

// 傳送字串輔助函式
void uart_puts(char *s) {
    while (*s) {
        if (*s == '\n') uart_putc('\r'); // 處理 \n -> \r\n
        uart_putc(*s++);
    }
}

void uart_puts_async(char *str) {
    while(*str) {
        if(*str == '\n') uart_putc_async('\r');
        uart_putc_async(*str++);
    }
}

// 比較兩個字串是否相等
// 回傳 0 代表相等，非 0 代表不相等
int compare_str(char *s1, char *s2) {
    while (*s1 && (*s1 == *s2)) {
        s1++;
        s2++;
    }
    return *(unsigned char *)s1 - *(unsigned char *)s2;
}

// 比較字串前 n 個字元
int compare_str_len(char *s1, char *s2, int n) {
    for (int i = 0; i < n; i++) {
        if (s1[i] != s2[i]) return s1[i] - s2[i];
        if (s1[i] == '\0') return 0;
    }
    return 0;
}

void uart_read_line(char *buffer) {
    int idx = 0;
    while (1) {
        char c = uart_getc();

        // 處理 Enter 鍵 (根據終端機設定可能是 \r 或 \n)
        if (c == '\r' || c == '\n') {
            buffer[idx] = '\0'; // 加上字串結束符號
            uart_puts("\r\n");  // 換行回傳給使用者看
            break;
        } 
        // 處理 Backspace (ASCII 為 8 或 127)
        else if (c == 8 || c == 127) {
            if (idx > 0) {
                idx--;
                // 在畫面上刪除最後一個字：退格 -> 空白 -> 退格
                uart_puts("\b \b"); 
            }
        } 
        // 處理一般字元
        else {
            if (idx < 100) { // 限制緩衝區大小防止溢位
                buffer[idx++] = c;
                uart_putc(c); // Echo 回傳給使用者看見自己打了什麼
            }
        }
    }
}

void uart_read_line_async(char *buffer) {
    int idx = 0;
    while (1) {
        char c = uart_getc_async();

        // 處理 Enter 鍵 (根據終端機設定可能是 \r 或 \n)
        if (c == '\r' || c == '\n') {
            buffer[idx] = '\0'; // 加上字串結束符號
            uart_puts_async("\r\n");  // 換行回傳給使用者看
            break;
        } 
        // 處理 Backspace (ASCII 為 8 或 127)
        else if (c == 8 || c == 127) {
            if (idx > 0) {
                idx--;
                // 在畫面上刪除最後一個字：退格 -> 空白 -> 退格
                uart_puts_async("\b \b"); 
            }
        } 
        // 處理一般字元
        else {
            if (idx < 100) { // 限制緩衝區大小防止溢位
                buffer[idx++] = c;
                uart_putc_async(c); // Echo 回傳給使用者看見自己打了什麼
            }
        }
    }
}

void uart_hex(uint32_t d) {
    unsigned int n;
    int c;
    // 我們要印出 32-bit 整數，所以是 8 個 16 進位數字 (8 nibbles)
    // 例如：0xA020D3 -> 0x00A020D3
    for (c = 28; c >= 0; c -= 4) {
        // 取出最高的 4 個 bit (Nibble)
        n = (d >> c) & 0xF;
        
        // 轉換成 ASCII
        // 0-9 對應 ASCII '0'-'9' (0x30-0x39)
        // A-F 對應 ASCII 'A'-'F' (0x41-0x46)
        n += (n > 9) ? 0x37 : 0x30; // 0x37 是 ('A' - 10) 的偏移量
        
        // 透過 UART 傳送字元
        uart_putc((char)n);
    }
}

void uart_hex_async(uint32_t d) {
    unsigned int n;
    int c;
    for (c = 28; c >= 0; c -= 4) {
        n = (d >> c) & 0xF;
        n += (n > 9) ? 0x37 : 0x30;
        uart_putc_async((char)n);
    }
}

void uart_hex_64(uint64_t d) {
    unsigned int n;
    int c;
    // 64-bit 整數有 16 個 Hex 數字 (16 * 4 = 64)
    // 所以從 Bit 60 開始，每次移動 4 bits
    for (c = 60; c >= 0; c -= 4) {
        // 取出最高的 4 個 bit
        n = (d >> c) & 0xF;

        // 轉換成 ASCII
        n += (n > 9) ? 0x37 : 0x30;

        // 傳送
        uart_putc((char)n);
    }
}

void uart_hex_64_async(uint64_t d) {
    unsigned int n;
    int c;
    for (c = 60; c >= 0; c -= 4) {
        n = (d >> c) & 0xF;
        n += (n > 9) ? 0x37 : 0x30;
        uart_putc_async((char)n);
    }
}

void uart_dec(uint64_t n) {
    // 0 的情況特別處理
    if (n == 0) {
        uart_putc('0');
        return;
    }

    // uint64_t 最大值約 1.8 x 10^19，所以 20 個字元夠用了
    char buffer[20]; 
    int i = 0;

    // 取出每一位數 (這是倒序的，例如 123 會變成 '3', '2', '1')
    while (n > 0) {
        buffer[i++] = (n % 10) + '0'; // 轉成 ASCII
        n /= 10;
    }

    // 反向印出
    while (--i >= 0) {
        uart_putc(buffer[i]);
    }
}

void uart_dec_async(uint64_t n) {
    // 0 的情況特別處理
    if (n == 0) {
        uart_putc_async('0');
        return;
    }

    // uint64_t 最大值約 1.8 x 10^19，所以 20 個字元夠用了
    char buffer[20]; 
    int i = 0;

    // 取出每一位數 (這是倒序的，例如 123 會變成 '3', '2', '1')
    while (n > 0) {
        buffer[i++] = (n % 10) + '0'; // 轉成 ASCII
        n /= 10;
    }

    // 反向印出
    while (--i >= 0) {
        uart_putc_async(buffer[i]);
    }
}

void uart_ptr(uint64_t n) {
    uart_puts("0x");
    uart_hex_64(n);
}

// 只等待硬體送完
void uart_flush() {
    while(!(get32(AUX_MU_LSR_REG) & 0x40)); 
}

// 等待軟體 Buffer 清空 + 硬體送完
void uart_drain_output_queue() {
    // 等待軟體 Ring Buffer 清空
    while (tx_head != tx_tail) {
        // 開啟中斷，讓 TX ISR 把資料搬給硬體
        enable_irq();
        
        // 睡覺等中斷
        asm volatile("wfi"); 
        
        // 醒來檢查時先關中斷
        disable_irq();
    }

    // 確保最後一筆塞進硬體的資料也送出去了
    uart_flush();
}

// 啟用 UART 中斷
void uart_enable_interrupt() {
    // 開啟 GPU 的 AUX 總機中斷 (Bit 29)
    unsigned int r = get32(ENABLE_IRQS_1);
    put32(ENABLE_IRQS_1, r | AUX_IRQ);

    // 開啟 Mini UART 的 RX 中斷
    // 注意：一開始不要開 TX 中斷，不然因為 TX 是空的，會一直觸發中斷
    unsigned int ier = get32(AUX_MU_IER_REG);
    put32(AUX_MU_IER_REG, ier | UART_IER_RX_ENABLE);
}

void uart_disable_interrupt() {
    put32(DISABLE_IRQS_1, AUX_IRQ);
}

void uart_enable_rx_interrupt() {
    unsigned int ier = get32(AUX_MU_IER_REG);
    put32(AUX_MU_IER_REG, ier | UART_IER_RX_ENABLE);
}

void uart_disable_rx_interrupt() {
    unsigned int ier = get32(AUX_MU_IER_REG);
    put32(AUX_MU_IER_REG, ier & ~UART_IER_RX_ENABLE);
}

void uart_enable_tx_interrupt() {
    unsigned int ier = get32(AUX_MU_IER_REG);
    put32(AUX_MU_IER_REG, ier | UART_IER_TX_ENABLE);
}

void uart_disable_tx_interrupt() {
    unsigned int ier = get32(AUX_MU_IER_REG);
    put32(AUX_MU_IER_REG, ier & ~UART_IER_TX_ENABLE);
}

// Bottom Half 任務
// 這是要在中斷開啟的狀態下執行的
void uart_rx_task(void *arg) {
    char c = (char)(uint64_t)arg; // 還原資料

    uint64_t flags = lock_irq();

    // 處理資料
    rx_buffer[rx_head++] = c;
    rx_head %= UART_BUFFER_SIZE;

    // Unmask Interrupt (處理完了，硬體可以送下一個中斷來了)
    uart_enable_rx_interrupt();

    unlock_irq(flags);
}

void uart_handler() {
    // 讀取 IIR (Interrupt Identification Register)
    // Bit 2:1 顯示中斷原因
    // 01 (0x2): Transmit holding register empty (可以寫資料了)
    // 10 (0x4): Receiver holds valid byte (有資料進來了)
    unsigned int iir = get32(AUX_MU_IIR_REG);

    if ((iir & 0x06) == 0x04) {
        // --- RX Interrupt (收到資料) ---
        // Mask Device Interrupt (防止重入)
        uart_disable_rx_interrupt();

        // Move Data (救資料)
        char c = (char)(get32(AUX_MU_IO_REG) & 0xFF);
        
        // Enqueue Task (掛號)
        // 傳入資料 c，優先權設為 NORMAL
        add_task(uart_rx_task, (void *)(uint64_t)c, PRIORITY_NORMAL);
    } 
    else if ((iir & 0x06) == 0x02) {
        // --- TX Interrupt (硬體空了，可以送資料) ---
        if (tx_head != tx_tail) {
            // Buffer 還有資料，拿出來寫入硬體
            char c = tx_buffer[tx_tail++];
            tx_tail %= UART_BUFFER_SIZE;
            put32(AUX_MU_IO_REG, c);
        } else {
            // Buffer 空了，沒東西可送
            // 關閉 TX 中斷，否則硬體會一直通知你「我是空的」，造成無限中斷 loop
            uart_disable_tx_interrupt();
        }
    }
}

