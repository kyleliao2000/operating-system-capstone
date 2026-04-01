.section .text
.global switch_to
.global get_current
.global thread_start

/*
 * void switch_to(struct thread *prev, struct thread *next)
 * x0 = prev thread pointer
 * x1 = next thread pointer
 */
switch_to:
    // 保存當前執行緒 (prev) 的 Context
    stp x19, x20, [x0, 16 * 0]
    stp x21, x22, [x0, 16 * 1]
    stp x23, x24, [x0, 16 * 2]
    stp x25, x26, [x0, 16 * 3]
    stp x27, x28, [x0, 16 * 4]
    stp fp, lr,   [x0, 16 * 5]
    
    // 保存 Stack Pointer
    mov x9, sp
    str x9, [x0, 16 * 6]

    // 載入下一個執行緒 (next) 的 Context
    ldp x19, x20, [x1, 16 * 0]
    ldp x21, x22, [x1, 16 * 1]
    ldp x23, x24, [x1, 16 * 2]
    ldp x25, x26, [x1, 16 * 3]
    ldp x27, x28, [x1, 16 * 4]
    ldp fp, lr,   [x1, 16 * 5]
    
    // 載入 Stack Pointer
    ldr x9, [x1, 16 * 6]
    mov sp, x9

    // 更新 TPIDR_EL1 (Thread Pointer ID Register) 指向當前執行緒
    msr tpidr_el1, x1
    
    ret

/*
 * thread_t *get_current()
 * 回傳 tpidr_el1 的值，代表目前執行緒的指標
 */
get_current:
    mrs x0, tpidr_el1
    ret

/*
 * 新執行緒的入口點 (Trampoline)
 * 我們在 thread_create 設定 lr = thread_start
 * 並把實際要跑的 function pointer 放在 x19，參數放在 x20
 */
thread_start:
    mov x0, x20         // 將放在 x20 的參數 (arg) 移動到 x0，這樣 C 函式就能接收到參數
    msr daifclr, #0xf   // 強制開啟中斷，讓新 thread 能接收 Timer 與 UART 訊號
    blr x19             // 執行 thread function
    bl thread_exit      // 如果 function return 了，自動呼叫 exit