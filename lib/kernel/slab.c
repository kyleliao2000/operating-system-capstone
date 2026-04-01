#include "slab.h"
#include "buddy.h"
#include "utils.h"
#include "uart.h"
#include "lock.h"

// 定義我們要支援的尺寸
// 16, 32, 48, 96, 128, 256 (你可以自己增減)
static object_pool_t pools[POOL_COUNT];
static const uint32_t pool_sizes[POOL_COUNT] = {16, 32, 48, 96, 128, 256, 512, 1024, 2048};

void slab_init() {
    for (int i = 0; i < POOL_COUNT; i++) {
        pools[i].slot_size = pool_sizes[i];
        pools[i].free_list = NULL;
    }
    uart_puts_async("Slab Allocator Initialized.\r\n");
}

// 找到適合的 Pool Index
static int get_pool_index(uint64_t size) {
    for (int i = 0; i < POOL_COUNT; i++) {
        if (size <= pools[i].slot_size) {
            return i;
        }
    }
    return -1; // 超過最大支援尺寸
}

// 跟 Buddy System 要一頁，切成小塊
static void expand_pool(int pool_idx) {
    // 透過 Buddy System 要一頁 (4KB)
    frame_t *frame = buddy_allocate(0);
    if (frame == NULL) {
        uart_puts_async("Error: Buddy system out of memory in slab expansion.\r\n");
        return;
    }

    // 標記這一頁屬於這個 Pool
    frame->pool_id = pool_idx;

    // 取得實體位址
    uint64_t phys_addr = (uint64_t)frame_to_phys(frame);
    
    // 切割成 Chunks
    uint32_t size = pools[pool_idx].slot_size;
    uint32_t chunk_count = PAGE_SIZE / size; // 4096 / size

    // 將這些空閒記憶體切成小塊
    // 我們直接在這些空閒記憶體上寫入 next 指標 (Embedded List)
    for (int i = 0; i < chunk_count; i++) {
        uint64_t current_chunk_addr = phys_addr + i * size;
        chunk_t *chunk = (chunk_t *)current_chunk_addr;
        
        // 將新切出來的塊掛回 Free List 頭部
        chunk->next = pools[pool_idx].free_list;
        pools[pool_idx].free_list = chunk;
    }
    
    uart_puts_async("[Slab Log] Expanded Pool-");
    uart_dec_async(size);
    uart_puts_async(" with Frame Index ");
    uart_dec_async(frame->index);
    uart_puts_async("\r\n");
}

void *kmalloc(uint64_t size) {
    uint64_t flags = lock_irq();

    // 選擇 Pool
    int pool_idx = get_pool_index(size);
    
    // 如果太大，這裡簡化處理：直接回傳 NULL (或者之後可以 fallback 到 buddy_allocate)
    if (pool_idx == -1) {
        unlock_irq(flags);
        uart_puts_async("Error: kmalloc size too big for pools (TODO: handle large alloc).\r\n");
        return NULL;
    }

    // 檢查是否有庫存，沒有就擴充
    if (pools[pool_idx].free_list == NULL) {
        expand_pool(pool_idx);
        // 如果擴充失敗 (OOM)
        if (pools[pool_idx].free_list == NULL) {
            unlock_irq(flags);
            return NULL;
        }
    }

    // 從 Free List 拿一塊出來
    chunk_t *chunk = pools[pool_idx].free_list;
    pools[pool_idx].free_list = chunk->next;

    // 清空 next 指標
    chunk->next = NULL; 

    unlock_irq(flags);

    // 回傳位址
    return (void *)chunk;
}

void kfree(void *ptr) {
    uint64_t flags = lock_irq();

    if (ptr == NULL) {
        unlock_irq(flags);
        return;
    }

    // 反查這個位址屬於哪個 Frame
    frame_t *frame = phys_to_frame(ptr);
    if (frame == NULL) {
        unlock_irq(flags);
        uart_puts_async("Error: kfree invalid address.\r\n");
        return;
    }

    // 檢查這個 Frame 屬於哪個 Pool
    int pool_idx = frame->pool_id;
    if (pool_idx == -1) {
        unlock_irq(flags);
        uart_puts_async("Error: This frame does not belong to any pool.\r\n");
        return;
    }

    // 把塊掛回該 Pool 的 Free List
    chunk_t *chunk = (chunk_t *)ptr;
    chunk->next = pools[pool_idx].free_list;
    pools[pool_idx].free_list = chunk;

    unlock_irq(flags);
    
    // [TODO] Page Reclaim: 當某一頁（4KB Page Frame）裡面切出來的所有小塊 (Chunks) 都已經被使用者 free 回來時，應該要把這一整頁歸還給底層的 Buddy System。
}

void slab_status() {
    uart_puts_async("--- Slab Allocator Status ---\r\n");
    for (int i = 0; i < POOL_COUNT; i++) {
        uart_puts_async("Pool-");
        uart_dec_async(pools[i].slot_size);
        uart_puts_async(": ");
        
        int count = 0;

        uint64_t flags = lock_irq();
        chunk_t *curr = pools[i].free_list;
        while(curr) {
            count++;
            curr = curr->next;
        }
        unlock_irq(flags);
        
        uart_dec_async(count);
        uart_puts_async(" free chunks\r\n");
    }
    uart_puts_async("-----------------------------\r\n");
}