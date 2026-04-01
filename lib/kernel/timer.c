#include "timer.h"
#include "utils.h"
#include "alloc.h"
#include "uart.h"
#include "task.h"
#include "slab.h"
#include "lock.h"

// Timer List 的頭指標 (Priority Queue Head)
static timer_event_t *timer_head = NULL;

void timer_init() {
    timer_head = NULL;
    core_timer_disable(); // 剛開始沒任務，先關閉硬體
}

uint64_t get_current_time() {
    uint64_t cnt = get_cntpct_el0();
    uint64_t frq = get_cntfrq_el0();
    return cnt / frq;
}

void add_timer(void (*callback)(void *), void *args, uint32_t duration_in_seconds) {
    // --- Critical Section Start (關中斷) ---
    uint64_t flags = lock_irq();

    // 配置記憶體
    timer_event_t *new_event = (timer_event_t *)kmalloc(sizeof(timer_event_t));
    if (new_event == NULL) {
        unlock_irq(flags);
        uart_puts("Error: Malloc failed in add_timer\r\n");
        return;
    }

    // 計算觸發的絕對時間
    uint64_t current_tick = get_cntpct_el0();
    uint64_t frq = get_cntfrq_el0();
    new_event->expires_at = current_tick + ((uint64_t)duration_in_seconds * frq);
    
    new_event->callback = callback;
    new_event->args = args;
    new_event->next = NULL;

    // 插入 Linked List (依時間排序)
    // Case A: List 是空的，或新事件比第一個事件還早 -> 插在頭部
    if (timer_head == NULL || new_event->expires_at < timer_head->expires_at) {
        new_event->next = timer_head;
        timer_head = new_event;

        // 更新硬體 Timer (CVAL)
        // 因為最新的任務比原本的還要早，所以要重設鬧鐘
        set_cntp_cval_el0(timer_head->expires_at);
        
        // 確保 Timer 是啟用的
        // 注意：這裡直接寫入 cntp_ctl_el0 = 1 即可，不需像 core_timer_enable 那樣重設 tval
        uint64_t ctl = 1;
        asm volatile("msr cntp_ctl_el0, %0" :: "r"(ctl));
    }
    // Case B: 插在中間或尾巴
    else {
        timer_event_t *current = timer_head;
        while (current->next != NULL && current->next->expires_at <= new_event->expires_at) {
            current = current->next;
        }
        new_event->next = current->next;
        current->next = new_event;
    }

    // --- Critical Section End (恢復中斷) ---
    unlock_irq(flags);
}

// Timer Bottom Half 處理函式
void timer_bh_handler(void *arg) {
    timer_event_t *event = (timer_event_t *)arg;
    
    // 執行真正的使用者 Callback
    if (event->callback) {
        event->callback(event->args);
    }
    
    // 釋放記憶體
    kfree(event);
}

void core_timer_handler() {
    // ==========================================
    // 處理使用者的 Timer 任務 (User Timers)
    // ==========================================
    // 直接讀取當前 CPU 的計數器數值 (Ticks)
    uint64_t current_tick = get_cntpct_el0();

    // 檢查 List 中所有「已經到期」的任務
    // 注意：這裡比較的是 Ticks，不是秒
    while (timer_head != NULL && timer_head->expires_at <= current_tick) {
        // 取出過期的任務
        timer_event_t *expired_event = timer_head;
        timer_head = timer_head->next; // 更新 Head 指向下一位

        // 將任務排入 Task Queue (Bottom Half)，稍後執行 callback
        add_task(timer_bh_handler, expired_event, PRIORITY_HIGH);
    }

    // ==========================================
    // 設定下一次的中斷 (System Heartbeat)
    // ==========================================
    // 這是 Lab 5 為了 Preemption 必須加的
    // 設定 Timer 在約 0.03 秒後再次觸發 (freq / 32)
    uint64_t frq = get_cntfrq_el0();
    uint64_t next_tick = frq >> 5;
    
    // 使用 tval (Timer Value, 倒數計時器) 設定相對時間
    // 這行執行下去，Timer 就會自動保持 Enable 狀態並開始倒數
    set_cntp_tval_el0(next_tick); 
}