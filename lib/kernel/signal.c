#include "thread.h"
#include "syscall.h"
#include "uart.h"
#include "lock.h"

// 這是我們將要放在 User Stack 上的 Trampoline 程式碼
// 對應 assembly:
// mov x8, 10  (syscall number for sigreturn)
// svc 0
// 0x... 是這兩行指令的 Hex Code (Little Endian)
// mov x8, 10 -> 0xd2800148
// svc 0      -> 0xd4000001
static unsigned int signal_trampoline_code[] = {0xd2800148, 0xd4000001};

// 檢查並執行訊號
void check_signal(trap_frame_t *tf) {
    thread_t *current = get_current();

    // 如果正在處理 Signal (巢狀)，則不處理新的
    if (current->signal_processing) return;

    // 檢查有沒有 Pending Signal
    if (current->sigpending == 0) return;

    // 優先處理 SIGKILL (9)
    if (current->sigpending & (1 << SIGKILL)) {
        uint64_t flags = lock_irq();
        current->sigpending &= ~(1 << SIGKILL);
        unlock_irq(flags);
        // 強制結束
        uart_puts("Process killed by SIGKILL\r\n");
        thread_exit();
        return;
    }

    // 處理一般註冊的 Signal
    for (int i = 0; i <= MAX_SIGNAL; i++) {
        if (current->sigpending & (1 << i)) {
            // 清除 Pending bit
            uint64_t flags = lock_irq();
            current->sigpending &= ~(1 << i);
            unlock_irq(flags);

            // 取得 User Registered Handler
            void (*handler)() = current->signal_handler[i];

            // 如果有註冊 Handler，就執行 Context Surgery
            if (handler) {
                // 備份目前的 Context
                current->signal_saved_tf = *tf;
                current->signal_processing = 1;

                // 準備 User Stack
                // 為了避免破壞原本程式的 Stack，我們往下移動一點 (Red Zone)
                // 並且把 Trampoline 程式碼複製上去
                char *user_sp = (char *)tf->sp_el0;
                
                // 預留空間放 Trampoline Code (例如 16 bytes)
                user_sp -= 16;
                // 對齊 16 bytes
                user_sp = (char *)((uint64_t)user_sp & ~0xF);

                // 複製 Trampoline Code 到 User Stack
                // 注意：這段記憶體必須是可執行的 (在 Lab 5 沒有 VM 保護，通常沒問題)
                // 我們簡單用指標寫入
                unsigned int *code_dest = (unsigned int *)user_sp;
                code_dest[0] = signal_trampoline_code[0];
                code_dest[1] = signal_trampoline_code[1];

                // 快取維護指令 (Cache Maintenance)
                // 1. 確保資料寫入完成
                // 2. 確保 I-Cache 重新讀取新的指令
                asm volatile("dsb ish"); // Data Synchronization Barrier
                asm volatile("isb");     // Instruction Synchronization Barrier

                // 修改 Trap Frame
                // PC (ELR_EL1) -> 指向 Handler
                tf->elr_el1 = (uint64_t)handler;
                
                // SP (SP_EL0) -> 新的 User Stack 位置 (給 Handler 用)
                tf->sp_el0 = (uint64_t)user_sp - 16; // SP 留一點緩衝區，確保不會有人誤寫覆蓋 Trampoline

                // LR (x30) -> 指向我們剛複製進去的 Trampoline Code
                // 這樣 Handler return 時就會跳去執行 syscall sigreturn
                tf->x30 = (uint64_t)user_sp;

                // 執行一個 Signal 後就返回，等待下次 check_signal 處理下一個
                return; 
            }
        }
    }
}