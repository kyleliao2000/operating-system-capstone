#include "buddy.h"
#include "utils.h"
#include "alloc.h"  // 使用 simple_malloc 來配置 Frame Array 本身
#include "uart.h"
#include "dtb.h"
#include "lock.h"

// 計算總頁數
#define TOTAL_PAGES     ((MEMORY_END - MEMORY_START) / PAGE_SIZE)

// 全域變數
static frame_t *frame_array = NULL;
static frame_t *free_list[MAX_ORDER]; // 每個 Order 的 Linked List Head

// 引入外部符號，讓我們知道 Kernel 和 Heap 在哪裡
extern char _start; // Kernel Start (defined in linker.ld)
extern char _end;   // Kernel End (defined in linker.ld)
extern void *dtb_ptr;
extern void *initramfs_start;
extern void *initramfs_end;
// 取得 simple_malloc 目前用到哪裡了
extern char *heap_ptr;

// 插入到 head
void list_add(frame_t **head, frame_t *node) {
    node->next = *head;
    node->prev = NULL;
    if (*head) {
        (*head)->prev = node;
    }
    *head = node;
}

void list_remove(frame_t **head, frame_t *node) {
    // 空指標檢查
    if (head == NULL || node == NULL) {
        return; 
    }

    if (node->prev) {
        // 情況 A：這不是第一個節點 (前面有人)
        // 動作：讓「前面的節點」直接指向「後面的節點」，跳過我(node)
        node->prev->next = node->next;
    } else {
        // 情況 B：node 宣稱自己是第一個節點 (prev == NULL)
        // 驗證！如果它前面沒人，那它必須等於目前的 *head！
        if (*head == node) {
            *head = node->next;
        } else {
            // 這個 node 根本不在這個 list 的頭部，
            // 它可能是個孤兒，或是傳錯 list 了。
            // 為了保護原本的 list，我們什麼都不做，只印出錯誤 Log。
            uart_puts_async("Error: list_remove node is not the head!\r\n");
            return;
        }
    }
    
    if (node->next) {
        // 情況 A：這不是最後一個節點 (後面有人)
        // 動作：讓「後面的節點」回頭指向「前面的節點」，跳過我(node)
        node->next->prev = node->prev;
    }
    // 情況 B (Else)：如果是最後一個節點，後面沒人，就不用做任何事。

    // 動作：把自己 (node) 的左右手放開。
    node->next = NULL;
    node->prev = NULL;
}

// --- Buddy System 核心 ---

void memory_reserve(uint64_t start, uint64_t end) {
    // 對齊調整
    // start 向下對齊 Page Boundary (確保涵蓋所有可能被用到的 byte)
    // end 向上對齊 Page Boundary
    uint64_t start_aligned = start & ~(PAGE_SIZE - 1);
    uint64_t end_aligned = (end + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);

    // 範圍檢查 (檢查 align 後有沒有超過可用的實體記憶體邊界)
    if (start_aligned < MEMORY_START) start_aligned = MEMORY_START;
    if (end_aligned > MEMORY_END) end_aligned = MEMORY_END;
    
    if (start_aligned >= end_aligned) return;

    // 轉換成 Index 並標記
    int start_idx = (start_aligned - MEMORY_START) / PAGE_SIZE;
    int end_idx = (end_aligned - MEMORY_START) / PAGE_SIZE;

    uart_puts_async("[Buddy Init] Reserving Memory: 0x");
    uart_hex_async(start_aligned);
    uart_puts_async(" - 0x");
    uart_hex_async(end_aligned);
    uart_puts_async(" (Index "); uart_dec_async(start_idx);
    uart_puts_async(" to "); uart_dec_async(end_idx); 
    uart_puts_async(")\r\n");

    // 因為 end_idx 是取 ceiling，所以 end_idx 是第一個不需要保留的 page 
    for (int i = start_idx; i < end_idx; i++) {
        frame_array[i].val = VAL_ALLOCATED; // 標記為已分配 (Reserved)
    }
}

void buddy_init() {
    // 配置 Frame Array (Metadata)
    // 這邊會用到 simple_malloc，這段記憶體等一下也要保留
    uint64_t total_pages = (MEMORY_END - MEMORY_START) / PAGE_SIZE;
    uint64_t array_size = total_pages * sizeof(frame_t);
    frame_array = (frame_t *)simple_malloc(array_size);

    // 初始化 Frame Array
    for (int i = 0; i < total_pages; i++) {
        frame_array[i].index = i;
        frame_array[i].val = VAL_BODY;
        frame_array[i].next = NULL;
        frame_array[i].prev = NULL;
        frame_array[i].pool_id = -1;
    }

    // 初始化 Free Lists
    for (int i = 0; i < MAX_ORDER; i++) {
        free_list[i] = NULL;
    }

    uart_puts_async("Buddy System Initializing...\r\n");

    // 執行保留 (Reservation)
    // 保留的邊界都是 [start, end)
    // 保留 Spin Table + Kernel Stack (0x0000 ~ _start)
    // 這會保留 0x0000 到 0x80000 之間的所有空間
    memory_reserve(0x0000, (uint64_t)&_start);

    // 合併保留 Kernel + Startup Heap
    // 如果有用 simple_malloc，heap_ptr 一定大於 _end，直接保留到 heap_ptr 即可
    if (heap_ptr != 0) {
        memory_reserve((uint64_t)&_start, (uint64_t)heap_ptr);
    } else {
        // 如果完全沒用到 simple_malloc，就只保留到 _end
        memory_reserve((uint64_t)&_start, (uint64_t)&_end);
    }

    // 保留 DTB
    if (dtb_ptr != 0) {
        uint64_t dtb_start = (uint64_t)dtb_ptr;
        // 讀取 totalsize (記得轉 Endian)
        struct fdt_header *header = (struct fdt_header *)dtb_ptr;
        uint32_t size = uint32_endian_swap(header->totalsize);
        memory_reserve(dtb_start, dtb_start + size);
    }

    // 保留 Initramfs
    if (initramfs_start != 0 && initramfs_end != 0) {
        memory_reserve((uint64_t)initramfs_start, (uint64_t)initramfs_end);
    }

    // 建構 Free Lists
    // 遍歷所有頁面，將連續的 Free Pages 合併並加入 List
    for (int i = 0; i < total_pages; ) {
        // 如果是被保留的，直接跳過
        if (frame_array[i].val == VAL_ALLOCATED) {
            i++;
            continue;
        }

        // 定義一個旗標，記錄是否成功合併
        int merged = 0;

        // 嘗試由大到小匹配 Order
        for (int order = MAX_ORDER - 1; order >= 0; order--) {
            // 檢查三個條件：
            // 1. Index 對齊 (Buddy 規則)
            // 2. 不會超出記憶體範圍
            // 3. 範圍內的所有頁面都是 Free 的 (沒有遇到 Reserved 的洞)
            int size = 1 << order;

            // 條件 1 & 2: 對齊檢查 + 邊界檢查
            if ((i % size == 0) && (i + size <= TOTAL_PAGES)) {
                
                // 條件 3: 內部完整性檢查 (不能有洞)
                int all_free = 1;
                for (int k = 0; k < size; k++) {
                    if (frame_array[i + k].val == VAL_ALLOCATED) {
                        all_free = 0;
                        break;
                    }
                }

                if (all_free) {
                    // --- 通過所有檢查！執行合併 ---

                    // 設定 Head 的 Order
                    frame_array[i].val = order;

                    // 加入對應的 Free List
                    list_add(&free_list[order], &frame_array[i]);

                    // Log (Optional, 看你想不想印這麼細)
                    // uart_puts_async("Add Free Block: Index "); uart_dec_async(i); 
                    // uart_puts_async(" Order "); uart_dec_async(order); uart_puts_async("\r\n");
                    
                    // 因為 i 到 i+size-1 都已經被處理了，直接跳到下一塊
                    i += size;
                    
                    // 設定旗標：告訴下面「我已經移動過 i 了，不用再加 1」
                    merged = 1;
                    
                    // 跳出內層迴圈 (break 只能跳一層)
                    break; 
                }
            }
        }

        // 判斷是否需要手動前進
        // 如果上面沒有成功合併任何區塊 (merged == 0，不過理論上不可能)
        // 我們只能往前移動一格，嘗試下一個位置
        if (!merged) {
            i++;
        }
    }

    uart_puts_async("Buddy System Initialized with Reservations.\r\n");
}

// 切割區塊 (Split)
frame_t* split_block(frame_t* block, int target_order) {
    // 當前區塊的 Order (從 val 讀取)
    int curr_order = block->val;

    // 持續切割直到符合 Target Order
    while (curr_order > target_order) {
        curr_order--; // 因為要切割，所以 current order 要減一

        // 算出夥伴 (Buddy) 的索引
        // 左半邊是 block 本身，右半邊是 Buddy
        // 因為這邊是要把大區塊切成兩半，所以 block 一定是左半邊
        int buddy_idx = block->index ^ (1 << curr_order);
        frame_t *buddy = &frame_array[buddy_idx];

        // 設定 Buddy 狀態
        buddy->val = curr_order; // 成為新的 Head
        
        // 將 Buddy 掛入對應的 Free List
        list_add(&free_list[curr_order], buddy);

        // Log
        uart_puts_async("[Buddy Log] Split: Order ");
        uart_dec_async(curr_order + 1);
        uart_puts_async(" -> ");
        uart_dec_async(curr_order);
        uart_puts_async(". Index ");
        uart_dec_async(block->index);
        uart_puts_async(" keeps half, Buddy Index ");
        uart_dec_async(buddy->index);
        uart_puts_async(" free.\r\n");

        // 更新自己的 Order (準備下一輪切割)
        block->val = curr_order;
    }
    return block;
}

frame_t* buddy_allocate(int order) {
    uint64_t flags = lock_irq();

    if (order < 0 || order >= MAX_ORDER) {
        unlock_irq(flags);
        uart_puts_async("Error: Invalid order request.\r\n");
        return 0;
    }

    // 尋找可用的區塊
    // 從請求的 Order 開始往上找，直到 MAX_ORDER
    int found_order = order;
    while (found_order < MAX_ORDER && free_list[found_order] == NULL) {
        found_order++;
    }

    // 沒找到
    if (found_order == MAX_ORDER) {
        unlock_irq(flags);
        uart_puts_async("Error: Out of memory (Buddy System).\r\n");
        return 0;
    }

    // 取出區塊
    frame_t *block = free_list[found_order];
    list_remove(&free_list[found_order], block);

    // 如果找到的區塊太大，進行 Split
    if (found_order > order) {
        block = split_block(block, order);
    }

    // 標記為 Allocated
    block->val = VAL_ALLOCATED;

    unlock_irq(flags);

    uart_puts_async("[Buddy Log] Success: Allocated Index ");
    uart_dec_async(block->index);
    uart_puts_async(" (Order ");
    uart_dec_async(order);
    uart_puts_async(")\r\n");

    return block;
}

void buddy_free(frame_t* frame, int order) {
    uint64_t flags = lock_irq();

    if (frame->val != VAL_ALLOCATED) {
        unlock_irq(flags);
        uart_puts_async("Error: Double free or invalid frame.\r\n");
        return;
    }

    int curr_order = order;
    int index = frame->index;

    uart_puts_async("[Buddy Log] Request Free: Index ");
    uart_dec_async(index);
    uart_puts_async(" (Order ");
    uart_dec_async(order);
    uart_puts_async(")\r\n");

    // 迭代合併 (Iterative Merge)
    while (curr_order < MAX_ORDER - 1) {
        // 計算 Buddy 索引: Index XOR (1 << order)
        int buddy_idx = index ^ (1 << curr_order);
        frame_t *buddy = &frame_array[buddy_idx];

        // 檢查是否可以合併
        // 條件：Buddy 必須是 Head (val == curr_order) 且在 Free List 中
        // 注意：這裡我們用 val 來判斷狀態。如果 Buddy 是 Allocated (-2) 或 Body (-1)，val 就不會等於 curr_order
        if (buddy->val == curr_order) {
            // Log
            uart_puts_async("[Buddy Log] Merge: Index ");
            uart_dec_async(index);
            uart_puts_async(" & ");
            uart_dec_async(buddy_idx);
            uart_puts_async(" -> Order ");
            uart_dec_async(curr_order + 1);
            uart_puts_async("\r\n");

            // 從 Free List 移除 Buddy (因為要被合併了)
            list_remove(&free_list[curr_order], buddy);
            
            // Buddy 變回 Body
            buddy->val = VAL_BODY;

            // 更新合併後的 Index (取較小者)
            if (buddy_idx < index) {
                index = buddy_idx;
                frame = buddy; // frame 指標指向新的 Head
            }

            curr_order++;
        } else {
            // 無法合併，停止
            break;
        }
    }

    // 將最終結果放回 Free List
    frame->val = curr_order;
    list_add(&free_list[curr_order], frame);

    unlock_irq(flags);
    
    uart_puts_async("[Buddy Log] Free Done. Block at Index ");
    uart_dec_async(index);
    uart_puts_async(" is now Order ");
    uart_dec_async(curr_order);
    uart_puts_async("\r\n");
}

// 轉換: Frame 結構 -> 實體位址
void *frame_to_phys(frame_t* f) {
    return (void *)(uint64_t)(MEMORY_START + f->index * PAGE_SIZE);
}

// 將實體位址轉換回 Frame 結構指標
frame_t* phys_to_frame(void* ptr) {
    uint64_t addr = (uint64_t)ptr;
    // 檢查範圍
    if (addr < MEMORY_START || addr >= MEMORY_END) return NULL;
    
    int index = (addr - MEMORY_START) / PAGE_SIZE;
    return &frame_array[index];
}

// 顯示當前狀態 (Debug 用)
void buddy_status() {
    uart_puts_async("--- Buddy System Status ---\r\n");
    for (int i = 0; i < MAX_ORDER; i++) {
        uart_puts_async("Order ");
        uart_dec_async(i);
        uart_puts_async(": ");
        
        int count = 0;

        uint64_t flags = lock_irq();
        frame_t *curr = free_list[i];
        while (curr) {
            count++;
            curr = curr->next;
        }
        unlock_irq(flags);
        
        uart_dec_async(count);
        uart_puts_async(" blocks\r\n");
    }
    uart_puts_async("---------------------------\r\n");
}
