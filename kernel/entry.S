.section .text
.global exception_handler
.global set_exception_vector_table

// 定義 Context Saving/Restoring 巨集
// save general registers to stack
.macro save_all
    // 調整 Stack Pointer (SP) 預留空間
    // 34 * 8 = 272 bytes。
    // 我們要存 (x0-x30 + spsr + elr + sp_el0)
    sub sp, sp, 272

    // 儲存通用暫存器 x0-x29
    // 使用 stp (Store Pair) 指令成對儲存
    // stp x0, x1, [sp, 16 * 0] 意思是由 sp + 0 的位置開始，
    // 寫入 x0 (8 bytes) 和 x1 (8 bytes)。
    stp x0, x1, [sp ,16 * 0]
    stp x2, x3, [sp ,16 * 1]
    stp x4, x5, [sp ,16 * 2]
    stp x6, x7, [sp ,16 * 3]
    stp x8, x9, [sp ,16 * 4]
    stp x10, x11, [sp ,16 * 5]
    stp x12, x13, [sp ,16 * 6]
    stp x14, x15, [sp ,16 * 7]
    stp x16, x17, [sp ,16 * 8]
    stp x18, x19, [sp ,16 * 9]
    stp x20, x21, [sp ,16 * 10]
    stp x22, x23, [sp ,16 * 11]
    stp x24, x25, [sp ,16 * 12]
    stp x26, x27, [sp ,16 * 13]
    stp x28, x29, [sp ,16 * 14]

    // 讀取系統暫存器
    mrs x21, spsr_el1
    mrs x22, elr_el1
    mrs x23, sp_el0

    // 儲存 x30, spsr_el1
    stp x30, x21, [sp, 16 * 15]

    // 儲存 elr_el1, sp_el0
    stp x22, x23, [sp, 16 * 16]
.endm

// load general registers from stack
.macro load_all
    // 讀取 elr_el1, sp_el0
    ldp x22, x23, [sp, 16 * 16]

    // 讀取 x30, spsr_el1
    ldp x30, x21, [sp, 16 * 15]

    // 寫回系統暫存器
    msr sp_el0, x23
    msr elr_el1, x22
    msr spsr_el1, x21

    // 讀取通用暫存器 x0-x29
    ldp x0, x1, [sp ,16 * 0]
    ldp x2, x3, [sp ,16 * 1]
    ldp x4, x5, [sp ,16 * 2]
    ldp x6, x7, [sp ,16 * 3]
    ldp x8, x9, [sp ,16 * 4]
    ldp x10, x11, [sp ,16 * 5]
    ldp x12, x13, [sp ,16 * 6]
    ldp x14, x15, [sp ,16 * 7]
    ldp x16, x17, [sp ,16 * 8]
    ldp x18, x19, [sp ,16 * 9]
    ldp x20, x21, [sp ,16 * 10]
    ldp x22, x23, [sp ,16 * 11]
    ldp x24, x25, [sp ,16 * 12]
    ldp x26, x27, [sp ,16 * 13]
    ldp x28, x29, [sp ,16 * 14]

    // 釋放 Stack 空間
    add sp, sp, 272
.endm

// EL0 Sync Wrapper (給 System Call 用)
el0_sync_wrapper:
    save_all
    mov x0, sp           // 傳入 Trap Frame 指標
    bl el0_sync_handler  // 呼叫 C
    load_all
    eret

// EL0 IRQ Wrapper (給 User Timer 用)
el0_irq_wrapper:
    save_all
    mov x0, sp
    bl el0_irq_handler
    load_all
    eret

// EL1 Sync Wrapper (給 Kernel Panic 用)
el1_sync_wrapper:
    save_all
    mov x0, sp
    bl el1_sync_handler
    load_all
    eret

// EL1 IRQ Wrapper (給 Kernel Timer 用)
el1_irq_wrapper:
    save_all
    mov x0, sp
    bl el1_irq_handler
    load_all
    eret

.align 11 // vector table should be aligned to 0x800
.global exception_vector_table
exception_vector_table:

    // --- 0x000 ~ 0x180: Current EL with SP0 ---
    b el1_sync_wrapper         // 0x000: Synchronous
    .org exception_vector_table + 0x080 // .org 指令用來調整接下來的程式碼位置，確保每個 Exception Handler 都在正確的位址
    b el1_irq_wrapper          // 0x080: IRQ
    .org exception_vector_table + 0x100
    b el1_sync_wrapper         // 0x100: FIQ
    .org exception_vector_table + 0x180
    b el1_sync_wrapper         // 0x180: SError

    // --- 0x200 ~ 0x380: Current EL with SPx ---
    .org exception_vector_table + 0x200
    b el1_sync_wrapper         // 0x200: Synchronous
    .org exception_vector_table + 0x280
    b el1_irq_wrapper          // 0x280: IRQ
    .org exception_vector_table + 0x300
    b el1_sync_wrapper         // 0x300: FIQ
    .org exception_vector_table + 0x380
    b el1_sync_wrapper         // 0x380: SError

    // --- 0x400 ~ 0x580: Lower EL using AArch64 (這是 User Program 會用到的) ---
    .org exception_vector_table + 0x400
    b el0_sync_wrapper         // 0x400: Synchronous (SVC System Call)
    .org exception_vector_table + 0x480
    b el0_irq_wrapper          // 0x480: IRQ (Timer Interrupt)
    .org exception_vector_table + 0x500
    b el1_sync_wrapper         // 0x500: FIQ
    .org exception_vector_table + 0x580
    b el1_sync_wrapper         // 0x580: SError

    // --- 0x600 ~ 0x780: Lower EL using AArch32 ---
    .org exception_vector_table + 0x600
    b el1_sync_wrapper
    .org exception_vector_table + 0x680
    b el1_sync_wrapper
    .org exception_vector_table + 0x700
    b el1_sync_wrapper
    .org exception_vector_table + 0x780
    b el1_sync_wrapper

// 設定 VBAR 的函式
set_exception_vector_table:
    adr x0, exception_vector_table
    msr vbar_el1, x0
    ret

// Child Process 的入口點
// 當 switch_to 切換到 Child 時，lr 會指向這裡
.global ret_from_fork
ret_from_fork:
    // 此時 sp 已經指向 Child 的 Kernel Stack (由 switch_to 設定)
    // 我們在 thread_fork 裡會把 Trap Frame 放在 Stack 的頂端
    // 所以直接執行 load_all 就可以恢復 context
    load_all

    // 回到 User Mode (EL0)
    // 這時候 sp_el0 會被 load_all 設定成 Child 的 User Stack
    // x0 會被設定成 0 (Fork return value for child)
    eret