#include "uart.h"
#include "power.h"
#include "mailbox.h"
#include "utils.h"
#include "cpio.h"
#include "alloc.h"
#include "dtb.h"
#include "timer.h"
#include "task.h"
#include "buddy.h"
#include "slab.h"
#include "thread.h"
#include "syscall.h"

// 用來傳遞給 Callback 的參數結構
typedef struct {
    char *message;
    uint64_t start_time; // 指令當下的時間
} timeout_args_t;

// 定義用來存 DTB 位址的全域變數
// 這裡不需要給初始值，因為它會被放在 BSS 區段，並由 start.S 填入數值
void *dtb_ptr;

// 定義全域變數，預設為 0，等到 DTB 解析後更新
uint64_t phy_memory_start = 0;
uint64_t phy_memory_end = 0;

// 用來存結果的全域變數 (在 ARM64 架構下，void * 這個指標是 8 Bytes (64 bits))
void *initramfs_start = 0;
void *initramfs_end = 0;

extern char _start; // Kernel Start (defined in linker.ld)
extern char _end;   // Kernel End (defined in linker.ld)

extern void set_exception_vector_table();

void dtb_init_callback(char *node_name, char *prop_name, int prop_len, void *prop_value) {
    // 確認目前的節點是不是 "chosen"
    if (compare_str(node_name, "chosen") == 0) {
        // 檢查屬性名稱
        if (compare_str(prop_name, "linux,initrd-start") == 0) {
            if (prop_len == 4) {
                // 情況 A: 32-bit Address
                uint32_t val = uint32_endian_swap(*(uint32_t *)prop_value);
                initramfs_start = (void *)(unsigned long)val;
            } 
            else if (prop_len == 8) {
                // 情況 B: 64-bit Address
                // 在 Big Endian 下，64-bit 是兩個 u32，高位在前 
                uint32_t high = uint32_endian_swap(*(uint32_t *)prop_value);
                uint32_t low  = uint32_endian_swap(*(uint32_t *)((char*)prop_value + 4));
                
                // 組合起來
                uint64_t val = ((uint64_t)high << 32) | low;
                initramfs_start = (void *)(unsigned long)val;
            }
            
            uart_puts("Found initramfs at: 0x");
            uart_hex((unsigned long)initramfs_start);
            uart_puts("\r\n");
        }
        else if (compare_str(prop_name, "linux,initrd-end") == 0) {
            if (prop_len == 4) {
                uint32_t val = uint32_endian_swap(*(uint32_t *)prop_value);
                initramfs_end = (void *)(unsigned long)val;
            } 
            else if (prop_len == 8) {
                uint32_t high = uint32_endian_swap(*(uint32_t *)prop_value);
                uint32_t low  = uint32_endian_swap(*(uint32_t *)((char*)prop_value + 4));
                uint64_t val = ((uint64_t)high << 32) | low;
                initramfs_end = (void *)(unsigned long)val;
            }
            
            uart_puts("Found initramfs end at: 0x");
            uart_hex((unsigned long)initramfs_end);
            uart_puts("\r\n");
        }
    }
    // 偵測 Memory Size
    else if (compare_str_len(node_name, "memory", 6) == 0) {
        if (compare_str(prop_name, "reg") == 0) {
            uint32_t *val = (uint32_t *)prop_value;
            uint64_t mem_start = 0;
            uint64_t mem_size = 0;

            // 情況 A: 8 bytes (32-bit Base + 32-bit Size) -> 這是現在遇到的情況
            if (prop_len == 8) {
                mem_start = uint32_endian_swap(val[0]);
                mem_size  = uint32_endian_swap(val[1]);
            } 
            // 情況 B: 16 bytes (64-bit Base + 64-bit Size)
            else if (prop_len == 16) {
                uint64_t addr_high = uint32_endian_swap(val[0]);
                uint64_t addr_low  = uint32_endian_swap(val[1]);
                mem_start = (addr_high << 32) | addr_low;

                uint64_t size_high = uint32_endian_swap(val[2]);
                uint64_t size_low  = uint32_endian_swap(val[3]);
                mem_size  = (size_high << 32) | size_low;
            }

            // 更新全域變數
            // 因為 rpi 3B+ 只有一個 memory node，所以可以直接覆寫
            phy_memory_start = mem_start;
            phy_memory_end = mem_start + mem_size;

            // 印出來確認
            uart_puts("[DTB] Memory Detected:\r\n");
            uart_puts("      Base: 0x"); uart_hex_64(mem_start); uart_puts("\r\n");
            uart_puts("      Size: 0x"); uart_hex_64(mem_size);  uart_puts("\r\n");
            uart_puts("      End : 0x"); uart_hex_64(phy_memory_end); uart_puts("\r\n");
        }
    }
}

void get_board_revision() {
    volatile unsigned int  __attribute__((aligned(16))) mailbox[36];
    
    // 1. 填寫 Header
    mailbox[0] = 7 * 4;              // buffer size in bytes
    mailbox[1] = REQUEST_CODE; 
    
    // 2. 填寫 Tag
    mailbox[2] = GET_BOARD_REVISION; // tag identifier
    mailbox[3] = 4;                  // maximum of request and response value buffer's length (request 跟 response 都有可能用到 buffer，所以取最大值)
    mailbox[4] = TAG_REQUEST_CODE; 
    mailbox[5] = 0;                  // value buffer (GPU 會填這裡)
    
    // 3. 填寫 End Tag
    mailbox[6] = END_TAG;

    // 4. 發送請求 (Channel 8) (CPU->GPU)
    if (mailbox_call(8, mailbox)) {
        uart_puts_async("Board Revision: 0x");
        uart_hex_async(mailbox[5]); 
        uart_puts_async("\r\n");
    } else {
        uart_puts_async("Mailbox call failed!\r\n");
    }
}

void get_arm_memory() {
    volatile unsigned int  __attribute__((aligned(16))) mailbox[36];

    // 1. 填寫 Header
    mailbox[0] = 8 * 4;             // 總長度：8 個 unsigned int (32 bytes)
    mailbox[1] = REQUEST_CODE;      // 初始狀態碼

    // 2. 填寫 Tag
    mailbox[2] = GET_ARM_MEMORY;    // Tag ID: Get ARM Memory
    mailbox[3] = 8;                 // Value Buffer Size: 需要 8 bytes (Base + Size)
    mailbox[4] = TAG_REQUEST_CODE;  // Request Code: 0
    mailbox[5] = 0;                 // 預留空間給 Base Address
    mailbox[6] = 0;                 // 預留空間給 Memory Size

    // 3. 填寫 End Tag
    mailbox[7] = END_TAG;           // 結束標記

    // 4. 發送請求 (Channel 8)
    if (mailbox_call(8, mailbox)) {
        uart_puts_async("ARM Memory Base: 0x");
        uart_hex_async(mailbox[5]);       // 印出 Base Address
        uart_puts_async("\r\n");

        uart_puts_async("ARM Memory Size: 0x");
        uart_hex_async(mailbox[6]);       // 印出 Size
        uart_puts_async("\r\n");
    } else {
        uart_puts_async("Mailbox call failed!\r\n");
    }
}

// Callback: 當時間到時會被 Timer ISR 呼叫
void timeout_callback(void *args_ptr) {
    timeout_args_t *args = (timeout_args_t *)args_ptr;
    
    uint64_t trigger_time = get_current_time();
    
    // 使用 Async Puts 避免死鎖或輸出錯亂
    uart_puts_async("\r\n[TIMEOUT] Message: ");
    uart_puts_async(args->message);
    
    uart_puts_async(" | Start: ");
    uart_dec_async(args->start_time);
    
    uart_puts_async("s | End: ");
    uart_dec_async(trigger_time);
    uart_puts_async("s\r\n");

    kfree(args->message);
    kfree(args);
}

// Shell Command Implementation
void cmd_setTimeout(char *arg_str) {
    if (arg_str == NULL) {
        uart_puts_async("Usage: setTimeout <MESSAGE> <SECONDS>\r\n");
        return;
    }

    // 解析參數 (MESSAGE 和 SECONDS)
    char *message = arg_str;
    char *seconds_str = NULL;
    
    // 尋找空白鍵分隔
    int i = 0;
    while (arg_str[i] != '\0') {
        if (arg_str[i] == ' ') {
            arg_str[i] = '\0';
            seconds_str = &arg_str[i + 1];
            break;
        }
        i++;
    }

    if (seconds_str == NULL) {
        uart_puts_async("Usage: setTimeout <MESSAGE> <SECONDS>\r\n");
        return;
    }

    // 將秒數字串轉成 uint32_t
    uint32_t duration = 0;
    int j = 0;
    while(seconds_str[j] != '\0') {
        if (seconds_str[j] >= '0' && seconds_str[j] <= '9') {
            duration = duration * 10 + (seconds_str[j] - '0');
        }
        j++;
    }

    // 配置參數結構
    timeout_args_t *args = (timeout_args_t *)kmalloc(sizeof(timeout_args_t));
    if (args == NULL) {
        uart_puts_async("Malloc failed\r\n");
        return;
    }

    // 複製訊息字串 (避免 Shell Buffer 被覆蓋)
    int msg_len = 0; 
    while(message[msg_len] != '\0') msg_len++;
    
    char *msg_buf = (char *)kmalloc(msg_len + 1);
    for(int k=0; k<=msg_len; k++) msg_buf[k] = message[k];

    args->message = msg_buf;
    args->start_time = get_current_time();

    // 加入 Timer
    add_timer(timeout_callback, args, duration);

    uart_puts_async("Timer set for ");
    uart_dec_async(duration);
    uart_puts_async(" seconds.\r\n");
}

// 模擬一個優先權很低，要做很久的任務
void heavy_work(void *arg) {
    uart_puts_async("=== Heavy Work START (Priority: LOW) ===\r\n");
    
    // 模擬繁重運算 (使用 volatile 防止編譯器優化掉迴圈)
    // 根據你的電腦速度，這個數字可能要調整 (目標是讓它跑個 3-5 秒)
    // RPi3 QEMU 大約需要 1-5 億次
    volatile uint64_t i;
    for (i = 0; i < 300000000; i++) {
        // 什麼都不做，只是燒 CPU 時間
    }

    uart_puts_async("=== Heavy Work END ===\r\n");
}

// 測試搶佔preemption的指令
void cmd_preempt() {
    uart_puts_async("Test: Add a Low Priority Task, then set a High Priority Timer...\r\n");
    
    // 為了測試方便，我們先設一個 1 秒後的 Timer (高優先權)
    // 這樣等一下 Heavy Work 跑到一半時，Timer 就會響
    timeout_args_t *args = (timeout_args_t *)simple_malloc(sizeof(timeout_args_t));
    args->message = "URGENT TIMER INTERRUPT!";
    args->start_time = get_current_time();
    add_timer(timeout_callback, args, 1); // 1秒後觸發

    // 加入低優先權任務
    add_task(heavy_work, NULL, PRIORITY_LOW);
    
    // 因為在 Shell 的 while(1) 裡通常沒有呼叫 run_task_queue，
    // 我們可以在這裡手動呼叫一次來啟動 Heavy Work。
    // (在完整的 OS，Shell 也是一個 Task，但在這裡 Shell 是主迴圈)
    run_task_queue();

    uart_puts_async("\r\n");
}

void cmd_test_allocator() {
    uart_puts_async("\n=======================================================\r\n");
    uart_puts_async("       Testing Dynamic Memory Allocator (Buddy + Slab)   \r\n");
    uart_puts_async("=======================================================\r\n\n");

    // 【階段一：初始狀態確認】
    uart_puts_async("[Phase 1] Initial State Verification\r\n");
    uart_puts_async("Recording the initial state of memory pools...\r\n");
    buddy_status();
    slab_status();
    
    // 【階段二：Slab 基礎配置與跨界測試】
    uart_puts_async("\n[Phase 2] Basic kmalloc and Alignment\r\n");
    
    // 測試 1: 請求 12 Bytes -> 預期會分配到 16 Bytes 的 Pool
    uart_puts_async("> kmalloc(12) ...\r\n");
    char *str1 = (char *)kmalloc(12);
    if (str1) {
        // 寫入資料，確保記憶體真的可以使用
        for (int i = 0; i < 11; i++) str1[i] = 'A' + i; // 寫入 A~K
        str1[11] = '\0';
        uart_puts_async("  Allocated at: 0x"); uart_hex_async((uint64_t)str1);
        uart_puts_async(" | Content: "); uart_puts_async(str1); uart_puts_async("\r\n");
    }

    // 測試 2: 請求 250 Bytes -> 預期會分配到 256 Bytes 的 Pool
    uart_puts_async("> kmalloc(250) ...\r\n");
    void *obj2 = kmalloc(250);
    if (obj2) {
        uart_puts_async("  Allocated at: 0x"); uart_hex_async((uint64_t)obj2); uart_puts_async("\r\n");
    }

    // 測試 3: 請求 512 Bytes -> 預期 Slab 無法處理，回傳 NULL
    uart_puts_async("> kmalloc(512) (Testing Size Limit) ...\r\n");
    void *huge_obj = kmalloc(512);
    if (huge_obj == NULL) {
        uart_puts_async("  [Correct] Slab rejected allocation larger than 256 Bytes.\r\n");
    }

    uart_puts_async("\n> Status after basic allocations:\r\n");
    buddy_status();
    slab_status();

    // 【階段三：Slab 壓力測試與觸發 Expansion】
    uart_puts_async("\n[Phase 3] Slab Pool Expansion (Stress Test)\r\n");
    // 策略：32 Bytes 的 Pool 一頁 (4096) 可以切出 128 個 chunk。
    // 我們故意要 130 個，逼迫它向 Buddy System 要第二頁！
    uart_puts_async("Allocating 130 objects of 32 Bytes to exhaust the first page...\r\n");
    
    void *ptrs[130];
    for (int i = 0; i < 130; i++) {
        ptrs[i] = kmalloc(32);
    }
    
    uart_puts_async("\n> Status after Expansion:\r\n");
    slab_status(); // 這裡應該會看到 Pool-32 剩下 126 個空位 (128 + 128 - 130)
    buddy_status(); // 注意！Buddy System 的 Order 0 數量應該會減少！

    // 【階段四：全面釋放與 Memory Leak 檢查】
    uart_puts_async("\n[Phase 4] Releasing Memory (kfree)\r\n");
    uart_puts_async("> Freeing Phase 2 objects...\r\n");
    kfree(str1);
    kfree(obj2);

    uart_puts_async("> Freeing Phase 3 objects (130 chunks)...\r\n");
    for (int i = 0; i < 130; i++) {
        kfree(ptrs[i]);
    }

    uart_puts_async("\n> Final Status Check (Should see many free chunks in Slab):\r\n");
    slab_status();
    buddy_status();

    uart_puts_async("=======================================================\r\n");
    uart_puts_async("               Memory Tests Completed!                 \r\n");
    uart_puts_async("=======================================================\r\n\n");
}

void thread_test_func(void *arg) {
    for(int i = 0; i < 5; ++i) { // 改成 5 次比較快看完
        thread_t *cur = get_current();
        uart_puts("Thread id: "); 
        uart_dec(cur->id);
        uart_puts(" loop: ");
        uart_dec(i);
        uart_puts("\r\n");
        
        delay(1000000); // 延遲一下方便觀察
        schedule();     // 主動讓出 CPU
    }
    // 函式結束後會自動跳去 thread_exit (因為 lr = thread_start)
}

// 負責載入並執行 User Program 的 Thread 函式
void exec_user_task(void *arg) {
    char *filename = (char *)arg;
    unsigned long filesize;
    
    // cpio_get_file 會回傳檔案內容的記憶體位址，並將檔案大小寫入 filesize
    char *source_addr = (char *)cpio_get_file(filename, &filesize);

    if (source_addr) {
        uart_puts_async("Loading program: ");
        uart_puts_async(filename);
        uart_puts_async("...\r\n");

        char *target_addr = (char *)USER_PROGRAM_ADDR;
        for (unsigned long i = 0; i < filesize; i++) {
            target_addr[i] = source_addr[i];
        }

        thread_t *current = get_current();
        
        // 動態分配專屬的 User Stack
        if (current->user_stack_frame == NULL) {
            current->user_stack_frame = buddy_allocate(0); // 借 4KB
            current->user_stack_base = (uint64_t)frame_to_phys(current->user_stack_frame) + PAGE_SIZE;
        }
        
        // 因為 jump_to_el0 不會 return，我們必須在這裡先釋放檔名字串的記憶體
        kfree(filename);

        // 跳轉到 User Program (正式降級為 EL0)
        jump_to_el0((void *)target_addr, (void *)current->user_stack_base);
    } else {
        uart_puts_async("Error: File not found: ");
        uart_puts_async(filename);
        uart_puts_async("\r\n");
        kfree(filename); // 找不到檔案也要釋放記憶體
        // 函式結束後，thread_start 會自動呼叫 thread_exit() 結束這個 Thread
    }
}

void kernel_shell_task(void *arg) {
    char input_buffer[100]; // 儲存指令的空間
    uart_puts("--- Welcome to Rpi3 Bare Metal Shell ---\r\n");

    while (1) {
        uart_puts_async("# "); // 顯示提示字元
        
        // 讀取使用者輸入
        uart_read_line_async(input_buffer);

        char *command = input_buffer;
        char *arg_str = 0; // 用來存指令後面的參數 (目前最多一個參數)

        // 字串切割
        int i = 0;
        while (input_buffer[i] != '\0') {
            // 找到第一個空白鍵
            if (input_buffer[i] == ' ') {
                input_buffer[i] = '\0'; // 切斷字串 (將空白變 null)
                arg_str = &input_buffer[i + 1]; // arg_str 指向空白後的下一個字元
                
                // 跳過連續的空白，例如 "exec   user.img"
                while (*arg_str == ' ') {
                    arg_str++;
                }
                
                // 如果切完後面沒東西了 (例如使用者只輸入 "exec ")
                if (*arg_str == '\0') arg_str = 0;
                
                break; // 只切第一個空白，後面當作完整參數
            }
            i++;
        }

        // 判斷指令並執行
        if (compare_str(command, "hello") == 0) {
            uart_puts_async("Hello World!\r\n");
        } 
        else if (compare_str(command, "help") == 0) {
            uart_puts_async("help  : print this help menu\r\n");
            uart_puts_async("hello : print Hello World!\r\n");
            uart_puts_async("reboot: reboot the device\r\n");
            uart_puts_async("board_revision : get the board revision\r\n");
            uart_puts_async("arm_memory : get the ARM memory info\r\n");
            uart_puts_async("ls    : list files in initrd\r\n");
            uart_puts_async("cat <filename> : print file content\r\n");
            uart_puts_async("malloc : test simple malloc function\r\n");
            uart_puts_async("exec <filename> : execute user program\r\n");
            uart_puts_async("async : test async UART functions\r\n");
            uart_puts_async("setTimeout <MESSAGE> <SECONDS> : set a timer\r\n");
            uart_puts_async("preempt : test preemptive task scheduling\r\n");
            uart_puts_async("allocator : test dynamic memory allocator\r\n");
        } 
        else if (compare_str(command, "reboot") == 0) {
            uart_puts_async("System Rebooting...\r\n");
            reset(100);
            while(1); 
        }
        else if (compare_str(command, "board_revision") == 0) {
            get_board_revision();
        }
        else if (compare_str(command, "arm_memory") == 0) {
            get_arm_memory();
        }
        else if (compare_str(command, "ls") == 0) {
            cpio_ls();
        }
        else if (compare_str(command, "cat") == 0) {
            if (arg_str) {
                cpio_cat(arg_str); // 使用切割出來的檔名
            } else {
                uart_puts_async("Usage: cat <filename>\r\n");
            }
        }
        else if (compare_str(command, "malloc") == 0) {
            // 請求分配 32 bytes 的空間
            // 由於 simple_malloc 有做 16-byte alignment，所以這裡實際上會佔用 32 bytes
            char *ptr = (char *)simple_malloc(32);

            if (ptr != 0) {
                // A. 印出位址：這是觀察重點
                uart_puts_async("Allocated at: 0x");
                uart_hex_async((uint64_t)ptr);
                uart_puts_async("\r\n");

                // B. 寫入測試：確認記憶體真的可以寫
                // 手動寫入字串 "Testing!"
                ptr[0] = 'T'; ptr[1] = 'e'; ptr[2] = 's'; ptr[3] = 't'; 
                ptr[4] = 'i'; ptr[5] = 'n'; ptr[6] = 'g'; ptr[7] = '!'; 
                ptr[8] = '\0';

                // C. 讀取測試
                uart_puts_async("Content: ");
                uart_puts_async(ptr);
                uart_puts_async("\r\n");
            } else {
                uart_puts_async("Allocation failed\r\n");
            }
        }
        else if (compare_str(command, "exec") == 0) {
            if (arg_str) {
                // 因為 input_buffer 在下一圈迴圈就會被覆寫，
                // 我們必須配置一塊新的記憶體把檔名複製下來，傳給新的 Thread。
                int len = strlen(arg_str) + 1;
                char *filename_copy = (char *)kmalloc(len);
                strcpy(filename_copy, arg_str);

                uart_puts_async("Spawning new thread to execute: ");
                uart_puts_async(filename_copy);
                uart_puts_async("\r\n");

                // 創造一個新的 Thread 去執行 exec_user_task
                // 把回傳的 thread 指標存起來
                thread_t *child = thread_create(exec_user_task, filename_copy);
                
                if (child) {
                    // Kernel Shell 進入等待狀態，停止讀取 UART
                    // 把鍵盤的控制權完全交給 User Program
                    wait_pid(child->id);
                    
                    // 等 User Program 結束後，Kernel Shell 才會醒來繼續執行
                    uart_puts_async("\r\n[Kernel Shell] User program exited. Shell restored.\r\n");
                }
            } else {
                uart_puts_async("Usage: exec <filename>\r\n");
            }
        }
        // 測試非同步 UART 的指令
        else if (compare_str(command, "async") == 0) {
            uart_puts_async("Starting Async UART Test...\r\n");
            
            // 模擬大量輸出
            uart_puts_async("=== Async Write Start ===\r\n");
            int i;
            for (i = 0; i < 20; i++) {
                uart_puts_async("This is a long string line ");
                uart_hex_async(i);
                uart_puts_async(" to fill the TX buffer.\r\n");
            }
            uart_puts_async("=== Async Write End ===\r\n");

            // 立刻印出這行，證明 CPU 已經拿回控制權
            // 如果這行在上面的長字串印完"之前"就出現，或穿插在中間，
            // 代表你的 Write 是非阻塞 (Non-blocking) 的！
            uart_puts("\r\n[Shell] Command finished! Control returned to shell.\r\n");
        }
        else if (compare_str(command, "setTimeout") == 0) {
            cmd_setTimeout(arg_str);
        }
        else if (compare_str(command, "preempt") == 0) {
            cmd_preempt();
        }
        else if (compare_str(command, "allocator") == 0) {
            cmd_test_allocator();
        }
        else if (compare_str(command, "") == 0) {
            // 使用者只按了 Enter，什麼都不做
        }
        else {
            uart_puts_async("Error: command '");
            uart_puts_async(command);
            uart_puts_async("' not found. Type 'help' for list.\r\n");
        }
    }
}

void main() {
    uart_init();

    uart_puts("DTB Address in Kernel: 0x");
    uart_hex((unsigned long)dtb_ptr);
    uart_puts("\r\n");

    uart_puts("Parsing Device Tree...\r\n");
    fdt_traverse(dtb_ptr, dtb_init_callback);

    // 檢查結果
    if (initramfs_start != 0) {
        uart_puts("Initramfs detected!\r\n");
        cpio_init(initramfs_start);
        uart_puts("Initramfs initialized.\r\n");
    } else {
        uart_puts("Initramfs not found in DTB!\r\n");
    }

    buddy_init();

    slab_init();

    // 初始化 Task Queue 機制
    // 必須在開啟任何中斷之前完成！
    task_init();
    uart_puts("Task Queue initialized.\r\n");

    set_exception_vector_table(); // 初始化 Exception Vector Table
    
    uint64_t tmp;
    asm volatile("mrs %0, cntkctl_el1" : "=r"(tmp));
    tmp |= 1; // Enable EL0PCTEN (Physical Counter Access)
    asm volatile("msr cntkctl_el1, %0" : : "r"(tmp));

    // 啟用 Core Timer
    core_timer_enable();
    uint64_t frq = get_cntfrq_el0();
    set_cntp_tval_el0(frq >> 5); // 設定初始值 (1/32 秒後觸發)

    uart_puts("Core Timer enabled.\r\n");

    uart_enable_interrupt();
    uart_puts("UART Interrupt enabled.\r\n");

    int el = get_current_el();
    uart_puts("Current Exception Level: ");
    uart_hex(el);
    uart_puts("\r\n");

    if (el == 1) {
        uart_puts("Success: Running in EL1\r\n");
    } else {
        uart_puts("Error: Still in EL2 or others\r\n");
    }

    // 這會把目前的執行流設為 ID 0
    thread_init(); 
    uart_puts("Thread system initialized.\r\n");

    // 創造 PID 1，讓它去跑 Bare-metal Shell
    thread_create(kernel_shell_task, NULL);

    // 開啟 CPU 層級的中斷 (EL1)
    // daifclr (DAIF Clear) 暫存器介面用來清除 Mask (即開啟中斷)
    // 0xf 代表清除所有旗標 (D, A, I, F)，這樣 CPU 才能接收 IRQ
    asm volatile("msr daifclr, #0xf");

    // PID 0 的最終歸宿：進入 idle 迴圈
    // 從此之後，PID 0 只負責在背景回收殭屍 (kill_zombies)
    uart_puts("PID 0 entering idle state...\r\n");
    idle();
}