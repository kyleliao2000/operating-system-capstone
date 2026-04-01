.section ".text"
.global _start

_start:
    // 呼叫 C 語言的 main
    bl      main
    
    // main 跑完了，執行 exit(0)
    // 這裡我們直接呼叫 syscall wrapper 的 exit
    mov     x0, 0
    bl      exit
    
    // 理論上不會跑到這裡
1:  b       1b