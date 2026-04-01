#ifndef TASK_H
#define TASK_H

#include "types.h"

// 定義優先權 (數值越大越緊急)
#define PRIORITY_IDLE  -1
#define PRIORITY_LOW    0
#define PRIORITY_NORMAL 1
#define PRIORITY_HIGH   2  // 例如: Timer
#define PRIORITY_URGENT 3  // 例如: 緊急硬體事件

typedef struct task {
    int64_t priority;      // 任務優先權
    void (*callback)(void *);
    void *args;
    struct task *next;
} task_t;

// 初始化
void task_init();

// 加入任務 (Top Half 呼叫)
void add_task(void (*callback)(void *), void *args, int64_t priority);

// 執行任務 (在 IRQ Handler 結束前呼叫)
void run_task_queue();

#endif