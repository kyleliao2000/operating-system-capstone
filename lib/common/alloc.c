#include "alloc.h"
#include "utils.h"
#include "lock.h"

// 告訴 C 語言，這個符號是在 Linker Script 裡定義的
// 我們取它的位址 (&_end) 就代表 Kernel 結束的地方，也就是 Heap 的開始
extern char _end;

// 定義一個靜態變數來記錄目前分配到哪裡了
// 初始值設為 0，代表還沒開始用
char* heap_ptr = 0;

// 當 Linker 找不到正牌的 kmalloc (例如在 Bootloader 階段) 時，會掉進這裡
void __attribute__((weak)) *kmalloc(uint64_t size) {
    // Bootloader 沒有 Buddy/Slab，只好退化使用最原始的 simple_malloc
    return simple_malloc(size);
}

// 當 Linker 找不到正牌的 kfree 時，會掉進這裡
void __attribute__((weak)) kfree(void *ptr) {
    // Bootloader 階段程式跑完就準備跳轉 Kernel 了，不需要回收記憶體，所以什麼都不做
}

void* simple_malloc(uint64_t size) {
    uint64_t flags = lock_irq();
    // 如果是第一次使用，將指標初始化到 _end 的位址
    if (heap_ptr == 0) {
        // 先取得 _end 的數值位址
        uint64_t start_addr = (uint64_t)&_end;

        // 強制對齊到 16 bytes 邊界
        // 例如: 0x81458 -> 0x81460
        start_addr = align_up(start_addr, 16);

        // 更新 heap_ptr
        heap_ptr = (char *)start_addr;
    }

    // [重要] 記憶體對齊 (Alignment)
    // 雖然不對齊 CPU 也能跑，但在 64-bit 系統上存取未對齊的記憶體會變慢
    // 且某些硬體指令要求位址必須是 8 或 16 的倍數。
    // 這裡我們強制讓 size 變成 16 的倍數 (例如 5 -> 16, 20 -> 32)
    uint64_t aligned_size = align_up(size, 16);

    // 保存目前的指標位置，這就是我們要回傳給使用者的位址
    void* allocated_space = (void*)heap_ptr;

    // 將指標往後移動，保留空間
    heap_ptr += aligned_size;

    unlock_irq(flags);

    // 回傳剛剛保存的位址
    return allocated_space;
}