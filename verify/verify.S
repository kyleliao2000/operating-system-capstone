// verify.S
.section .text
.global _start

_start:
    mov x8, 10   // 設定 syscall number 為 10 (sigreturn)
    svc 0        // 呼叫 system call