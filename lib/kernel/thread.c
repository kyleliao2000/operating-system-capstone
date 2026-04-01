#include "thread.h"
#include "uart.h"
#include "buddy.h"
#include "slab.h"
#include "syscall.h" // 為了 trap_frame_t
#include "utils.h"   // 為了 memcpy
#include "lock.h"

// 外部宣告 switch_to (在 assembly)
extern void switch_to(thread_t *prev, thread_t *next);
// 外部宣告 thread_start (在 assembly)
extern void thread_start();

static thread_t dummy_head_node;
static thread_t *run_queue = &dummy_head_node; // run_queue 永遠指向 Dummy Head
static uint64_t thread_cnt = 0;

// 初始化執行緒系統
// 將目前的執行流 (Kernel Main) 視為第一個 Thread
void thread_init() {
    // 初始化 Dummy Head
    run_queue->id = -1; 
    run_queue->status = THREAD_DEAD; // 標記為 DEAD，確保不會被排程
    run_queue->next = run_queue;
    run_queue->prev = run_queue;

    // 為 Main Thread 分配結構
    thread_t *main_thread = (thread_t *)kmalloc(sizeof(thread_t));

    // 將剛分配的記憶體全部清零，確保初始狀態乾淨
    memset(main_thread, 0, sizeof(thread_t));
    
    main_thread->id = thread_cnt++; // PID 0
    main_thread->status = THREAD_RUNNING;
    main_thread->func = NULL;
    main_thread->kernel_stack_frame = NULL; // Main stack 不是我們分配的，不需 free
    
    // 將 Main Thread 掛到 Dummy Head 之後
    main_thread->next = run_queue;
    main_thread->prev = run_queue;
    run_queue->next = main_thread;
    run_queue->prev = main_thread;

    // 將 tpidr_el1(Thread Process ID Register, EL1) 指向 main thread
    // 這樣 get_current() 才能正常運作
    asm volatile("msr tpidr_el1, %0" :: "r"(main_thread));
    // 每個 core 都有自己的 tpidr_el1，是給 OS 來存放當前執行緒指標的
    // 如果用全域變數來存放 current thread，會有多 core 同時存取同一個變數的問題
}

thread_t *thread_create(void (*func)(void *), void *arg) {
    thread_t *t = (thread_t *)kmalloc(sizeof(thread_t));

    memset(t, 0, sizeof(thread_t));
    
    t->status = THREAD_READY;
    t->func = func;

    // 分配 Stack (使用 Buddy System 分配一頁 4KB)
    t->kernel_stack_frame = buddy_allocate(0); // Order 0 = 4KB
    if (!t->kernel_stack_frame) {
        uart_puts("Error: Failed to allocate stack for thread\r\n");
        kfree(t);
        return NULL;
    }

    // Kernel Thread 暫時沒有 User Stack
    t->user_stack_frame = NULL;
    t->user_stack_base = 0;

    // 計算 Stack Top (向下生長，所以是 base + 4096)
    uint64_t stack_top = (uint64_t)frame_to_phys(t->kernel_stack_frame) + PAGE_SIZE;

    // 初始化 Context
    // 設定 lr 為 thread_start (Trampoline)，這樣當 thread 被 switch_to 時，會跳去 thread_start
    t->context.lr = (uint64_t)thread_start;
    t->context.sp = stack_top;
    t->context.fp = stack_top; 
    
    // 設定 x19 為目標函式，x20 為傳入的參數
    t->context.x19 = (uint64_t)func;
    t->context.x20 = (uint64_t)arg;

    uint64_t flags = lock_irq();

    t->id = thread_cnt++;

    // 加入 Run Queue (加在 current 的後面)
    thread_t *current = get_current();
    t->prev = current;
    t->next = current->next;
    current->next->prev = t;
    current->next = t;

    unlock_irq(flags);

    return t;
}

void schedule() {
    // 進入 schedule 前，先關閉中斷保護自己
    uint64_t flags = lock_irq();

    thread_t *current = get_current();
    
    // Round-Robin: 找下一個非 ZOMBIE 的 thread
    thread_t *next = current->next;

    // 只要 next 是 ZOMBIE「或者」是 Dummy Head，且還沒繞回自己，就繼續往下找
    while ((next->status == THREAD_ZOMBIE || next == run_queue) && next != current) {
        next = next->next;
    }

    // 如果只剩下自己，就不用切換，繼續執行原本的 thread
    if (next == current) {
        // 檢查自己是不是 ZOMBIE
        if (current->status == THREAD_ZOMBIE) {
            // 把 User Program 的最後遺言送完
            uart_drain_output_queue();

            // 全世界都死光了，OS 任務結束
            uart_puts("\r\n[System] All threads are dead. System Halt.\r\n");

            // 把 Kernel 的遺言送完
            uart_drain_output_queue();

            while (1) { asm volatile("wfi"); } // 讓 CPU 進入無限迴圈/省電模式
        }
        // 如果自己還活著，那就繼續跑
        return;
    }

    // 更新狀態
    // 如果 current 是因為呼叫 thread_exit() 而進來 schedule 的，它的狀態在進來前就已經被改成 ZOMBIE 了，這時候就不會把它改成 READY
    if (current->status == THREAD_RUNNING) {
        current->status = THREAD_READY;
    }
    next->status = THREAD_RUNNING;

    // 執行切換
    switch_to(current, next);

    // 切換回來後，恢復中斷狀態
    unlock_irq(flags);
}

void thread_exit() {
    thread_t *current = get_current();
    current->status = THREAD_ZOMBIE;
    schedule(); // 永遠不會回來
}

void kill_zombies() {
    uint64_t flags = lock_irq();

    // 從 Dummy Head 的下一個 (第一個真實 Thread) 開始巡邏
    thread_t *curr = run_queue->next;

    // 只要還沒繞回 Dummy Head，就繼續找
    while (curr != run_queue) {
        // 先記好下一步，避免 curr 被 free 掉後找不到路
        thread_t *next_node = curr->next;

        if (curr->status == THREAD_ZOMBIE) {
            // 因為有 Dummy Head，絕對不會發生 prev 或 next 是 NULL
            // 【拔除節點】這牽涉到 Run Queue，必須在鎖內完成
            curr->prev->next = curr->next;
            curr->next->prev = curr->prev;

            // 【暫時解鎖】拔出來後，這個 curr 已經脫離系統了，別人找不到它
            // 所以我們可以安心解鎖，讓中斷可以進來
            unlock_irq(flags);
            
            // 回收資源
            if (curr->kernel_stack_frame) buddy_free(curr->kernel_stack_frame, 0);
            if (curr->user_stack_frame) buddy_free(curr->user_stack_frame, 0);
            kfree(curr);
            
            uart_puts("Reclaimed Zombie Thread\r\n");

            // 【重新上鎖】準備檢查下一個節點
            flags = lock_irq();
        }
        
        // 走到下一步
        curr = next_node;
    }
    unlock_irq(flags);
}

void idle() {
    while (1) {
        kill_zombies(); // 回收屍體
        schedule();     // 把 CPU 讓給別人
        // 如果沒有其他 Thread，這裡會立刻被 schedule 回來，形成 loop
    }
}

thread_t *thread_create_child(trap_frame_t *parent_tf) {
    // ==============================================
    // 在 Kernel 中建立一個新的 thread_t 結構體來管理這個新生命
    // ==============================================
    thread_t *current = get_current();
    thread_t *child = (thread_t *)kmalloc(sizeof(thread_t));

    memset(child, 0, sizeof(thread_t));

    child->status = THREAD_READY; // 因為 Child 建立好後還不能馬上跑（CPU 還在 Parent 手上），它必須乖乖排進 Run Queue 等待 Scheduler 挑選
    child->func = NULL; // 一般的 thread_create 會指定一個 C 函式去跑。但 fork 出來的 Child 是要「接續 Parent 的執行進度」，而不是跑新函式，所以這裡是 NULL (後續會透過 ret_from_fork 處理)

    // ==============================================
    // 處理 Kernel Stack (存放 Trap Frame)
    // ==============================================
    child->kernel_stack_frame = buddy_allocate(0); // 4KB Kernel Stack
    if (!child->kernel_stack_frame) {
        uart_puts("Fork Error: OOM (Kernel Stack)\r\n");
        kfree(child);
        return NULL;
    }
    
    uint64_t child_kstack_base = (uint64_t)frame_to_phys(child->kernel_stack_frame) + PAGE_SIZE;
    
    // 計算 Trap Frame 在 Kernel Stack 中的位置
    // 我們要把 Parent 的 TF 複製到 Child Stack 中 (就是頂端往下放一個 TF)
    uint64_t tf_size = sizeof(trap_frame_t);
    uint64_t child_tf_addr = child_kstack_base - tf_size;
    
    // 複製 Trap Frame: Parent -> Child
    memcpy((void *)child_tf_addr, (void *)parent_tf, tf_size);
    
    // 取得 Child 的 TF 指標方便修改
    trap_frame_t *child_tf = (trap_frame_t *)child_tf_addr;

    // 修改 Child 的回傳值 (x0) 為 0
    child_tf->x[0] = 0;

    // ==============================================
    // 處理 User Stack (Deep Copy)
    // ==============================================
    // 分配一頁新的實體記憶體給 Child 當 User Stack
    child->user_stack_frame = buddy_allocate(0);
    if (!child->user_stack_frame) {
        uart_puts("Fork Error: OOM (User Stack)\r\n");
        buddy_free(child->kernel_stack_frame, 0);
        kfree(child);
        return NULL;
    }
    
    uint64_t child_ustack_phys = (uint64_t)frame_to_phys(child->user_stack_frame);
    uint64_t child_ustack_base = child_ustack_phys + PAGE_SIZE;

    child->user_stack_base = child_ustack_base;

    // 計算 User Stack 用了多少空間
    uint64_t parent_ustack_base = current->user_stack_base;
    uint64_t stack_used = parent_ustack_base - parent_tf->sp_el0; // 計算目前 SP 距離底座多遠

    // Child 的 SP = Child 的底座 - 同樣的距離
    uint64_t dest_addr = child->user_stack_base - stack_used;
    memcpy((void *)dest_addr, (void *)parent_tf->sp_el0, stack_used); // 複製 Stack 內容

    // 更新 Child TF 的 SP_EL0
    // 因為沒有 VM，Child 的 SP 必須指向它自己的實體位址
    child_tf->sp_el0 = dest_addr;

    // 更新 Child TF 的 FP (x29)
    // 如果 FP 指向舊的 Stack，Stack Trace 或某些存取會壞掉
    if (parent_tf->x[29] != 0) {
        uint64_t fp_offset = parent_ustack_base - parent_tf->x[29];
        child_tf->x[29] = child->user_stack_base - fp_offset;
    }

    // ==============================================
    // 設定 CPU Context (為了 switch_to)
    // ==============================================
    // 當 Child 被 switch_to 選中時
    // SP 要設為 Kernel Stack 上 Trap Frame 的位置 (因為 ret_from_fork 會接著用)
    child->context.sp = child_tf_addr;
    
    // PC (lr) 要設為 ret_from_fork，這樣 switch_to 結束後會跳去那裡
    extern void ret_from_fork();
    child->context.lr = (uint64_t)ret_from_fork;

    // ==============================================
    // 設定 Signal 相關欄位
    // ==============================================
    // 複製 Parent 的 Signal Handlers (POSIX 規定 Fork 要繼承 Handler)
    for (int i = 0; i <= MAX_SIGNAL; i++) {
        child->signal_handler[i] = current->signal_handler[i];
    }

    // 確保 Child 的 Signal 狀態是乾淨的
    child->sigpending = 0;       // Pending 信號不繼承
    child->signal_processing = 0;// 確保沒有正在處理訊號

    uint64_t flags = lock_irq();
    
    child->id = thread_cnt++;
    
    // ==============================================
    // 加入 Run Queue
    // ==============================================
    thread_t *current_node = get_current();
    child->prev = current_node;
    child->next = current_node->next;
    current_node->next->prev = child;
    current_node->next = child;

    unlock_irq(flags);

    return child;
}

// 透過 PID 終止執行緒
void thread_kill(int pid, int signal) {
    thread_t *target = NULL;

    uint64_t flags = lock_irq();

    thread_t *curr = run_queue->next; // 從第一個真實 Thread 開始

    // 遍歷尋找目標
    while (curr != run_queue) {
        if (curr->id == pid) {
            target = curr;
            break;
        }
        curr = curr->next;
    }

    // 如果沒找到，或目標已經是殭屍/死亡，就直接返回
    if (target == NULL || target->status == THREAD_ZOMBIE || target->status == THREAD_DEAD) {
        unlock_irq(flags);
        uart_puts("Kill Error: Target PID not found or already dead.\r\n");
        return;
    }

    // 設定對應的 Signal Bit
    target->sigpending |= (1 << signal);

    unlock_irq(flags);
    
    // Log
    uart_puts("Signal sent to PID ");
    uart_dec(pid);
    uart_puts(", Signal ");
    uart_dec(signal);
    uart_puts("\r\n");
}

// 等待指定的執行緒結束
void wait_pid(int pid) {
    while (1) {
        int found = 0;
        int is_dead = 0;
        
        // 進入 Critical Section，關閉中斷保護 List 遍歷
        uint64_t flags = lock_irq();

        thread_t *curr = run_queue->next; // 從第一個真實 Thread 開始
        while (curr != run_queue) {
            if (curr->id == pid) {
                found = 1;
                // 如果狀態是 ZOMBIE 或 DEAD，代表它已經結束了
                if (curr->status == THREAD_ZOMBIE || curr->status == THREAD_DEAD) {
                    is_dead = 1;
                }
                break;
            }
            curr = curr->next;
        }
        
        // 恢復中斷狀態
        unlock_irq(flags);
        
        // 判斷是否需要繼續等
        // 1. 如果 found == 0，代表這個 Thread 已經被 PID 0 (kill_zombies) 回收清除了 -> 等待結束
        // 2. 如果 is_dead == 1，代表它宣告死亡，只是還沒被清掉 -> 等待結束
        if (!found || is_dead) {
            break;
        }
        
        // 目標還活著，讓出 CPU 給別人跑，晚點再回來檢查
        schedule();
    }
}