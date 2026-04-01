.section .text
.global get32
.global put32
.global delay
.global get_current_el
.global jump_to_el0
.global core_timer_enable
.global core_timer_disable
.global get_cntfrq_el0
.global get_cntpct_el0
.global set_cntp_tval_el0
.global set_cntp_cval_el0

/* * get32(unsigned long addr)
 * x0: 存放 addr (記憶體位址)
 * 回傳: w0 (讀取到的 32-bit 值)
 */
get32:
    ldr w0, [x0]        /* Load Register: 從 x0 指向的位址讀取 32 bits 到 w0 */
    ret                 /* Return: 返回呼叫者 */

/* * put32(unsigned long addr, unsigned int val)
 * x0: 存放 addr
 * w1: 存放 val (因為是 unsigned int，用 w1 暫存器)
 */
put32:
    str w1, [x0]        /* Store Register: 將 w1 的值寫入到 x0 指向的位址 */
    ret                 /* Return */

/* * delay(unsigned long count)
 * x0: 存放 count
 */
delay:
    subs x0, x0, #1     /* x0 = x0 - 1，並更新狀態旗標 (Flags) */
    bne delay           /* Branch if Not Equal: 如果結果不為 0 (Z flag == 0)，跳回 delay */
    ret                 /* Return */

get_current_el:
    mrs x0, CurrentEL   // 讀取系統暫存器
    lsr x0, x0, #2      // CurrentEL 的值在 bit [3:2]，所以右移 2 位
    ret

/*
 * jump_to_el0(void *start_address, void *stack_ptr)
 * x0: User Program 的起始位址 (將存入 elr_el1)
 * x1: User Stack 的堆疊頂端 (將存入 sp_el0)
 */
jump_to_el0:
    // 先關閉中斷，保護 elr_el1 和 spsr_el1 不被中斷覆蓋
    msr daifset, #0xf
    
    // 設定 spsr_el1 (Saved Program Status Register)
    // M[3:0] = 0000 (EL0t) -> 切換到 EL0 且使用 SP_EL0
    // DAIF   = 0000 (開啟所有中斷)
    mov x2, 0
    msr spsr_el1, x2

    // 設定 elr_el1 (Exception Link Register)
    // eret 之後，PC (Program Counter) 會變成這個位址
    msr elr_el1, x0

    // 設定 sp_el0 (User Stack Pointer)
    // User Program 自己的堆疊
    msr sp_el0, x1

    // 返回 User Space
    eret

core_timer_enable:
    // [lab3]
    // 先把 Timer 本身關掉 (以防萬一)
    // 由 add_timer 來決定何時開啟
    # mov x0, 0
    # msr cntp_ctl_el0, x0

    // [lab5]
    // 因為需要 Preemption，所以直接啟用 Timer
    mov x0, 1
    msr cntp_ctl_el0, x0
    
    // Unmask Timer Interrupt (在 Core0 Interrupt Control)
    // 0x40000040 是 Core0 Timer IRQ Control 的位址
    mov x0, 2            // Bit 1 對應到 CNTP (Physical Timer)
    ldr x1, =0x40000040
    str w0, [x1]         // 寫入
    ret

core_timer_disable:
    mov x0, 0
    msr cntp_ctl_el0, x0    // 將 Control Register 設為 0 (Disable)
    ret

// 讀取計時器頻率
get_cntfrq_el0:
    mrs x0, cntfrq_el0
    ret

// 讀取目前計數值 (開機到現在跳了幾下)
// 注意：cntpct_el0 是 64-bit
get_cntpct_el0:
    mrs x0, cntpct_el0
    ret
    
// 設定倒數計時器 (給 C 語言重設時間用)
set_cntp_tval_el0:
    msr cntp_tval_el0, x0
    ret

set_cntp_cval_el0:
    msr cntp_cval_el0, x0   // 將 x0 (uint64_t) 寫入比較值暫存器
    ret
