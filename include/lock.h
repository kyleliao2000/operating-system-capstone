#ifndef LOCK_H
#define LOCK_H

#include "types.h"

// 儲存當前中斷狀態，並關閉中斷 (Lock)
static inline uint64_t lock_irq(void) {
    uint64_t flags;
    asm volatile("mrs %0, daif" : "=r"(flags)); // 讀取當前狀態
    asm volatile("msr daifset, #0xf");          // 關閉中斷
    return flags;
}

// 恢復之前的中斷狀態 (Unlock)
static inline void unlock_irq(uint64_t flags) {
    asm volatile("msr daif, %0" :: "r"(flags)); // 恢復舊狀態
}

// 單純開啟中斷 (Unmask ALL)
static inline void enable_irq(void) {
    asm volatile("msr daifclr, #0xf");
}

// 單純關閉中斷 (Mask ALL)
static inline void disable_irq(void) {
    asm volatile("msr daifset, #0xf");
}

#endif