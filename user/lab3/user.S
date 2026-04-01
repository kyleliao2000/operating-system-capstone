# lab3 的測試程式
.section ".text"
.global _start
_start:
    mov x0, 0
1:
    add x0, x0, 1
    svc 0x87
    cmp x0, 5
    blt 1b
1:
    b 1b