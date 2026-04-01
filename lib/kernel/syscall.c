#include "syscall.h"
#include "thread.h"
#include "uart.h"
#include "types.h" // for size_t
#include "mailbox.h"
#include "cpio.h"
#include "utils.h"
#include "signal.h"
#include "slab.h"

// --- Kernel 暫存區設定 ---
// 為了避免 Stack Overflow，我們把它放在 Global (BSS Section)
// 限制：總參數長度不超過 512 Bytes，參數個數不超過 16 個
#define MAX_CMD_LEN 512
#define MAX_ARGC 16

// 定義 User Program 的最大空間限制
#define USER_MAX_SIZE 0x10000 // 64KB

// getpid
int sys_getpid() {
    thread_t *current = get_current();
    return current->id;
}

// uart_read
size_t sys_uart_read(char buf[], size_t size) {
    for (size_t i = 0; i < size; i++) {
        // 如果 Buffer 空了，CPU 會在 Kernel 裡睡覺 (wfi) 或 context switch
        // 直到 UART RX 中斷喚醒它
        buf[i] = uart_getc_async();
    }
    return size;
}

// uart_write
// 注意：標準 OS 應該要檢查 buf 是否為合法的 User Space 位址
// 但 Lab 5 簡化，我們直接讀取即可
size_t sys_uart_write(const char buf[], size_t size) {
    for (size_t i = 0; i < size; i++) {
        uart_putc_async(buf[i]);
    }
    return size;
}

// exec
int sys_exec(trap_frame_t *tf, const char *name, char *const argv[]) {
    // 動態分配 buffer
    char *k_arg_buffer = kmalloc(MAX_CMD_LEN); // 存放字串內容本身 (所有字串都存在這)
    char **k_argv_ptrs = kmalloc(MAX_ARGC * 8); // 存放指向字串內容的指標

    // ==========================================
    // 備份 (Backup to Kernel)
    // ==========================================
    int argc = 0;
    int data_idx = 0; // 記錄 k_arg_buffer 用了多少

    if (argv != NULL) {
        // 計算 argc
        while (argv[argc] != NULL) {
            argc++;
        }
        
        if (argc >= MAX_ARGC) {
            uart_puts("Exec Error: Too many arguments.\r\n");
            return -1;
        }

        // 開始備份每個字串
        for (int i = 0; i < argc; i++) {
            const char *src_str = argv[i];
            int len = strlen(src_str) + 1; // 含 \0

            // 檢查緩衝區夠不夠放
            if (data_idx + len >= MAX_CMD_LEN) {
                uart_puts("Exec Error: Argument too long.\r\n");
                return -1;
            }

            // 紀錄指標：指向 Kernel Buffer 目前的位置
            k_argv_ptrs[i] = &k_arg_buffer[data_idx];

            // 複製內容：從 User Memory -> Kernel Buffer
            strcpy(k_argv_ptrs[i], src_str);

            // 移動 index
            data_idx += len;
        }
        k_argv_ptrs[argc] = NULL; // 結尾 NULL
    }

    // ==========================================
    // 載入程式碼 (Load Code)
    // ==========================================
    // 此時舊的 User Memory (包含 Code 和 Stack) 都可以被破壞了
    
    unsigned long filesize;
    char *source_addr = (char *)cpio_get_file((char *)name, &filesize);

    if (source_addr == NULL) {
        uart_puts("Exec failed: File not found.\r\n");
        return -1;
    }

    char *target_addr = (char *)USER_PROGRAM_ADDR;
    for (unsigned long i = 0; i < filesize; i++) {
        target_addr[i] = source_addr[i];
    }
    
    // 清空剩餘的空間 (BSS + Security)
    // 只有當檔案小於最大空間時才需要清空
    if (filesize < USER_MAX_SIZE) {
        // 從檔案結尾處開始清空
        // 清空的大小 = 總空間 - 檔案大小
        memset(target_addr + filesize, 0, USER_MAX_SIZE - filesize);
    }

    // ==========================================
    // 重建堆疊 (Restore to User Stack)
    // ==========================================

    // 取得當前執行緒
    thread_t *current = get_current();

    // 如果沒有 User Stack，就分配一個
    if (current->user_stack_frame == NULL) {
        current->user_stack_frame = buddy_allocate(0);
        current->user_stack_base = (uint64_t)frame_to_phys(current->user_stack_frame) + PAGE_SIZE;
    }
    
    // 初始化 SP 指標 (從 Stack Base 開始往下長)
    char *user_sp = (char *)current->user_stack_base;

    // 我們需要紀錄每個字串在 "User Stack" 上的新位址
    // 注意：不能直接用 k_argv_ptrs，因為那是 Kernel 的位址
    char *user_argv_new_ptrs[MAX_ARGC]; 

    if (argc > 0) {
        // 搬運字串內容 (String Area)
        for (int i = 0; i < argc; i++) {
            char *val = k_argv_ptrs[i]; // 從 Kernel Buffer 拿出來
            int len = strlen(val) + 1; // 算出長度 (包含 \0)
            
            // 往下移動 SP
            user_sp -= len;
            
            // 複製內容：Kernel Buffer -> User Stack
            char *dest = user_sp;
            for(int j=0; j<len; j++) { dest[j] = val[j]; }

            // 紀錄這個字串在 User Stack 上的位址
            user_argv_new_ptrs[i] = user_sp;
        }

        // 計算指標陣列需要的大小
        unsigned long ptr_size = (argc + 1) * 8;

        // 預留空間
        user_sp -= ptr_size;

        // 在寫入資料「之前」，先做 Stack 最終對齊 (16-byte Alignment)
        // 這樣可以確保 argv[0] 位於 16-byte boundary
        user_sp = (char *)((unsigned long)user_sp & ~0xF);
        
        unsigned long *uargv = (unsigned long *)user_sp;
        for (int i = 0; i < argc; i++) {
            uargv[i] = (unsigned long)user_argv_new_ptrs[i];
        }
        uargv[argc] = 0; // NULL Terminator
    }

    // ==========================================
    // 更新 Trap Frame (Context)
    // ==========================================

    // 設定 PC (新程式入口)
    tf->elr_el1 = USER_PROGRAM_ADDR;

    // 設定 SP (剛算好的新 Stack Top)
    tf->sp_el0 = (unsigned long)user_sp;

    // 重設狀態 (回到 User Mode EL0、開中斷)
    tf->spsr_el1 = 0; 

    // 設定參數 (根據 ARM64 Calling Convention)
    // x0 = argc
    // x1 = argv (就是 user_sp 目前的位置，因為它指向指標陣列的開頭)
    tf->x[0] = argc;
    tf->x[1] = (unsigned long)user_sp;

    // 清空其他暫存器 (安全性)
    for(int i = 2; i <= 30; i++) {
        tf->x[i] = 0;
    }

    return 0;
}

// fork
int sys_fork(trap_frame_t *tf) {
    // 呼叫我們剛剛寫的函式，傳入目前的 Trap Frame
    thread_t *child = thread_create_child(tf);
    
    if (child == NULL) {
        return -1;
    }
    
    // Parent 收到 Child 的 PID
    return child->id;
}

// exit (直接呼叫 thread_exit)
void sys_exit(int status) {
    thread_exit();
}

// mbox_call
int sys_mbox_call(unsigned char ch, unsigned int *mbox) {
    // [安全性注意] 
    // 在有 VM 的情況下，這裡必須檢查 mbox 指標是否指向合法的 User Space。
    // 目前 Lab 5 尚未實作 VM，所以直接相信 User 傳來的指標。
    
    // 直接呼叫 Kernel 的 mailbox_call
    // 轉成 volatile 是因為 mailbox 涉及硬體 IO
    return mailbox_call(ch, (volatile unsigned int *)mbox);
}

// [Legacy] 舊版的 Kill，只接受 PID，行為是直接殺死 (SIGKILL)
void sys_kill_legacy(int pid) {
    // 呼叫底層實作，強制帶入 SIGKILL (9)
    thread_kill(pid, SIGKILL); 
}

// 讓 User 主動放棄 CPU
void sys_schedule() {
    schedule();
}

// sys_signal: 註冊 Handler
void sys_signal(int signal, void (*handler)()) {
    if (signal < 0 || signal > MAX_SIGNAL || signal == SIGKILL) {
        // SIGKILL 不允許被覆蓋，或是 signal 號碼不合法
        return; 
    }
    thread_t *current = get_current();
    current->signal_handler[signal] = handler;
}

// 新版的 POSIX Kill，接受 PID 和 Signal
void sys_kill(int pid, int signal) {
    thread_kill(pid, signal);
}

// sys_sigreturn: Handler 跑完後回歸
// 負責還原現場
void sys_sigreturn(trap_frame_t *tf) {
    thread_t *current = get_current();

    // 檢查是否真的在處理 Signal
    if (current->signal_processing == 0) {
        // 這是非法呼叫，殺掉它或報錯
        thread_kill(current->id, SIGKILL);
        return;
    }
    
    // 還原備份的 Trap Frame
    // 這樣 eret 之後就會回到原本被中斷的地方
    *tf = current->signal_saved_tf;
    
    // 解除 Signal 處理狀態
    current->signal_processing = 0;
}

// System Call Table 路由 (Dispatcher)
// 這會被 exception.c 呼叫
void syscall_router(trap_frame_t *tf) {
    uint64_t syscall_num = tf->x[8]; // x8 存放 System Call 代號
    int64_t ret_val = 0;

    switch (syscall_num) {
        case 0: // getpid
            ret_val = sys_getpid();
            tf->x[0] = ret_val;
            break;
        case 1: // uart_read
            ret_val = sys_uart_read((char *)tf->x[0], tf->x[1]);
            tf->x[0] = ret_val;
            break;
        case 2: // uart_write
            ret_val = sys_uart_write((const char *)tf->x[0], tf->x[1]);
            tf->x[0] = ret_val;
            break;
        case 3: // exec
            ret_val = sys_exec(tf, (const char *)tf->x[0], (char *const *)tf->x[1]);
            // 如果 exec 成功 (ret_val == 0)，不要覆蓋 x0
            // 因為 x0 已經變成 argc 了
            if (ret_val != 0) {
                tf->x[0] = ret_val; // 只有失敗 (-1) 才要寫回 x0
            }
            break;
        case 4: // fork
            ret_val = sys_fork(tf);
            tf->x[0] = ret_val;
            break;
        case 5: // exit
            sys_exit(tf->x[0]);
            break;
        case 6: // mbox_call
            ret_val = sys_mbox_call((unsigned char)tf->x[0], (unsigned int *)tf->x[1]);
            tf->x[0] = ret_val;
            break;
        case 7: // Old Kill (Basic Exercise)
            sys_kill_legacy((int)tf->x[0]);
            break;
        case 8: // signal(int signal, void (*handler)())
            sys_signal((int)tf->x[0], (void (*)())tf->x[1]);
            break;
        case 9: // New POSIX Kill (Advanced Exercise), kill(int pid, int signal)
            sys_kill((int)tf->x[0], (int)tf->x[1]);
            break;
        case 10: // sigreturn()
            sys_sigreturn(tf);
            break;
        case 11: // schedule / yield
            sys_schedule();
            break;
        default:
            uart_puts("Error: Unknown System Call: ");
            uart_dec(syscall_num);
            uart_puts("\r\n");
            break;
    }
}