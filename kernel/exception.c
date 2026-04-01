#include "uart.h"
#include "utils.h"
#include "irq.h"
#include "timer.h"
#include "syscall.h"
#include "task.h"
#include "thread.h"
#include "lock.h"

#define CORE0_IRQ_SOURCE 0x40000060

extern void check_signal(trap_frame_t *tf);

void uart_handler();

void irq_entry() {
    // 讀取 Core 0 的中斷來源暫存器
    unsigned int source = get32(CORE0_IRQ_SOURCE);

    // 檢查 Bit 1 是否為 1 (代表 Core Timer 中斷)
    if (source & 0x2) { 
        core_timer_handler();
        // 處理完後，這個 Bit 會因為你在 handler 裡寫入了 tval 而自動清除
    }
    // 檢查 Bit 8 是否為 1 (代表 GPU 第二級中斷)
    if (source & 0x100) {
        // 讀取 GPU 第二級中斷暫存器
        unsigned int pending = get32(IRQ_PENDING_1);
        
        // 檢查 Bit 29 (Aux Int)
        if (pending & (1 << 29)) {
            // 讀取 AUX 內部的狀態暫存器
            unsigned int aux_irq = get32(AUX_IRQ_REG);
            
            // 檢查 Bit 0 (Mini UART)
            if (aux_irq & 1) {
                uart_handler();
            }
        }
    }

    if(!((source & 0x2) || (source & 0x100))) {
        uart_puts("Unknown IRQ source\r\n");
    }
}

// [EL0 Sync] 處理 User 的 System Call
void el0_sync_handler(trap_frame_t *tf) {
    uint64_t esr, elr;
    asm volatile ("mrs %0, esr_el1" : "=r"(esr));
    asm volatile ("mrs %0, elr_el1" : "=r"(elr));

    // 主動開啟中斷！(Unmask DAIF)
    // 讓 System Call 執行時，依然可以接收 UART 鍵盤中斷與 Timer 中斷
    enable_irq();
    
    // 取得 Exception Class (EC)，位於 ESR 的第 26-31 bits
    uint64_t ec = (esr >> 26) & 0x3F;

    if (ec == 0x15) { // SVC 指令 (System Call)
        syscall_router(tf);
    } else {
        uart_puts("### User Mode Crash ###\r\n");
        uart_puts("Exception Class (EC): 0x"); uart_hex(ec); uart_puts("\r\n");
        uart_puts("ESR_EL1: 0x"); uart_hex_64(esr); uart_puts("\r\n");
        uart_puts("ELR_EL1 (PC): 0x"); uart_hex_64(elr); uart_puts("\r\n");
        
        // 為了除錯，這裡死迴圈停住
        while(1);
    }

    // 在 Syscall 完成後，檢查有沒有訊號要處理
    check_signal(tf);

    // 返回 Assembly (load_all) 之前，必須關閉中斷！
    // 防止 load_all 恢復暫存器到一半時被中斷打斷，導致 elr_el1 遭到硬體覆蓋
    disable_irq();
}

// [EL0 IRQ] 處理 User 的硬體中斷 (Timer/UART)
void el0_irq_handler(trap_frame_t *tf) {
    // 呼叫原本的 irq_entry 來處理硬體細節
    irq_entry(); 
    
    // 處理完硬體後，檢查是否需要切換 task (Preemption)
    run_task_queue();

    schedule();

    // 在中斷處理完準備回去前，檢查訊號
    check_signal(tf);
}

// [EL1 Sync] 處理 Kernel 自己的 Bug (Panic)
void el1_sync_handler(trap_frame_t *tf) {
    uart_puts("Panic: Synchronous Exception in EL1\r\n");
    uint64_t esr, elr;
    asm volatile ("mrs %0, esr_el1" : "=r"(esr));
    asm volatile ("mrs %0, elr_el1" : "=r"(elr));
    uart_puts("ESR: 0x"); uart_hex_64(esr); uart_puts("\r\n");
    uart_puts("ELR: 0x"); uart_hex_64(elr); uart_puts("\r\n");
    while(1);
}

// [EL1 IRQ] 處理 Kernel 執行時被插隊的中斷
void el1_irq_handler(trap_frame_t *tf) {
    irq_entry();
    run_task_queue();
    schedule();
}
