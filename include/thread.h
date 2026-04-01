#ifndef THREAD_H
#define THREAD_H

#include "types.h"
#include "syscall.h" // 為了 trap_frame_t
#include "signal.h"
#include "buddy.h"   // 為了 frame_t

// 執行緒狀態
#define THREAD_RUNNING 0
#define THREAD_READY   1
#define THREAD_ZOMBIE  2
#define THREAD_DEAD    3

// CPU Context (Callee-saved registers)
// 必須與 switch.S 中的順序完全一致
typedef struct cpu_context {
    uint64_t x19;
    uint64_t x20;
    uint64_t x21;
    uint64_t x22;
    uint64_t x23;
    uint64_t x24;
    uint64_t x25;
    uint64_t x26;
    uint64_t x27;
    uint64_t x28;
    uint64_t fp; // x29，frame pointer，指向當前 stack frame 的起始位置
    uint64_t lr; // x30，link register，儲存函式返回地址
    uint64_t sp; // stack pointer，指向當前 stack 的頂端
} cpu_context_t;

typedef struct thread {
    cpu_context_t context;                      // 必須在 offset 0
    int id;                                     // Thread ID
    int status;                                 // 狀態
    struct thread *next;                        // 為了讓 CPU 知道 「下一棒交給誰」 (排程)
    struct thread *prev;                        // 為了讓 OS 能 「快速把人踢出隊伍」 (回收資源)
    frame_t *kernel_stack_frame;
    frame_t *user_stack_frame;
    uint64_t user_stack_base;                   // 供 fork 運算用的 User Stack 頂端位址
    void (*func)(void *arg);                    // 該執行緒要跑的函式

    // Signal 相關欄位
    int sigpending;                             // Bitmask: 1 代表有訊號待處理
    void (*signal_handler[MAX_SIGNAL + 1])();   // 函式指標陣列
    int signal_processing;                      // 旗標: 是否正在處理 Signal (避免巢狀)
    trap_frame_t signal_saved_tf;               // 備份原本的 Trap Frame
} thread_t;

void thread_init();
thread_t *thread_create(void (*func)(void *arg), void *arg);
void schedule();
void thread_exit();
void idle();
thread_t *thread_create_child(trap_frame_t *parent_tf);
void thread_kill(int pid, int signal);
void wait_pid(int pid);

extern thread_t *get_current();

#endif