#include "task.h"
#include "alloc.h"
#include "uart.h"
#include "slab.h"
#include "lock.h"

static task_t *task_head = NULL;

// 紀錄「當前正在執行的 Task」的優先權
// 初始值設為最低，這樣任何任務進來都能搶佔
static int64_t current_task_priority = PRIORITY_IDLE; 

void task_init() {
    task_head = NULL;
    current_task_priority = PRIORITY_IDLE;
}

// 建立並插入任務 (依優先權排序，高的在前面)
void add_task(void (*callback)(void *), void *args, int64_t priority) {
    // 儲存中斷狀態並關中斷
    uint64_t flags = lock_irq();

    task_t *new_task = (task_t *)kmalloc(sizeof(task_t));
    new_task->priority = priority;
    new_task->callback = callback;
    new_task->args = args;
    new_task->next = NULL;

    // Sorted Insert (Priority Queue)
    if (task_head == NULL || new_task->priority > task_head->priority) {
        new_task->next = task_head;
        task_head = new_task;
    } else {
        task_t *curr = task_head;
        // 找到第一個優先權 "小於" 新任務的位置前一個
        while (curr->next != NULL && curr->next->priority >= new_task->priority) {
            curr = curr->next;
        }
        new_task->next = curr->next;
        curr->next = new_task;
    }

    unlock_irq(flags); // 恢復中斷狀態
}

// 執行任務佇列
// 這裡會處理 Nested Interrupt 與 Preemption
void run_task_queue() {
    uint64_t flags = lock_irq(); // 儲存呼叫者的狀態，並進入 Critical Section

    while (1) {
        // 檢查是否有任務，且該任務優先權 > 當前正在跑的任務
        if (task_head == NULL || task_head->priority <= current_task_priority) {
            unlock_irq(flags); // 恢復狀態並離開
            break; // 沒有更高優先權的任務，返回原本的執行緒
        }

        // 取出任務
        task_t *task = task_head;
        task_head = task_head->next;

        // 更新當前優先權
        int64_t prev_priority = current_task_priority;
        current_task_priority = task->priority;

        // 開啟中斷，執行任務 (Bottom Half)
        // 這裡允許更緊急的任務插隊 (Recursive call run_task_queue)
        enable_irq();
        
        task->callback(task->args);

        // 關閉中斷，準備還原
        disable_irq();

        // 還原狀態
        current_task_priority = prev_priority;

        // 釋放記憶體
        kfree(task);
        
        // 繼續迴圈，檢查還有沒有其他高優先權任務
    }
}