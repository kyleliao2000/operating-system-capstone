SECTIONS
{
    . = 0x80000;    /* Rpi3 核心起始位址 */
    
    .text : { KEEP(*(.text.boot)) *(.text .text.*) }
    .rodata : { *(.rodata .rodata.*) } /* 存放字串常量 */
    .data : { *(.data .data.*) }       /* 已初始化的全域變數 */
    
    /* (NOLOAD) 是防止 objcopy 把 BSS section 打包進 kernel8.img 中，這會增加 UART 從電腦傳到 rpi 的時間 */
    .bss (NOLOAD) : {
        . = ALIGN(16);
        __bss_start = .;    /* BSS 起點標籤 */
        *(.bss .bss.*)
        __bss_end = .;      /* BSS 終點標籤 */
    }
    
    _end = .;
}