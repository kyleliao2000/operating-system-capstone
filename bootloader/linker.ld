SECTIONS
{
    . = 0x60000;    /* Rpi3 核心起始位址 */

    __boot_start = .;    /* 定義開頭符號，給 memcpy 用 */

    .text : { KEEP(*(.text.boot)) *(.text .text.*) }
    .rodata : { *(.rodata .rodata.*) } /* 存放字串常量 */
    .data : { *(.data .data.*) }       /* 已初始化的全域變數 */

    /* 定義程式碼結束位置 (BSS 之前)，這是我們要搬運的長度 */
    __boot_end = .;
    
    /* (NOLOAD) 是防止 objcopy 把 BSS section 打包進 bootloader.img 中，這會增加 GPU(start.elf) 從 SD 卡讀進記憶體的時間 */
    .bss (NOLOAD) : {
        . = ALIGN(16);
        __bss_start = .;    /* BSS 起點標籤 */
        *(.bss .bss.*)
        __bss_end = .;      /* BSS 終點標籤 */
    }
    
    _end = .;
}

/* 計算 Bootloader 的實際大小 (不含 BSS) */
__boot_size = __boot_end - __boot_start;