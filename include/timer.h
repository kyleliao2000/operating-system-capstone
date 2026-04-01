#ifndef TIMER_H
#define TIMER_H

#include "types.h"

// Timer 事件結構
typedef struct timer_event {
    uint64_t expires_at;        // 絕對時間 (Tick Count)，使用 64-bit 防止溢位
    void (*callback)(void *);   // Callback 函式
    void *args;                 // 參數指標
    struct timer_event *next;   // 下一個節點
} timer_event_t;

// 初始化
void timer_init();

// 新增 Timer：duration 使用 uint32_t (秒數通常不會太大)
void add_timer(void (*callback)(void *), void *args, uint32_t duration_in_seconds);

// 取得當前時間 (秒)
uint64_t get_current_time();

// Timer Bottom Half 處理函式
void timer_bh_handler(void *arg);

// 核心 Timer 中斷處理
void core_timer_handler();

#endif