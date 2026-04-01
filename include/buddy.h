#ifndef BUDDY_H
#define BUDDY_H

#include "types.h"

#define PAGE_SIZE       4096        // 4KB
#define MAX_ORDER       10          // 0~9, 最大區塊 2^9 * 4KB = 2MB

extern uint64_t phy_memory_start;
extern uint64_t phy_memory_end;

#define MEMORY_START    phy_memory_start
#define MEMORY_END      phy_memory_end

// 狀態定義
#define VAL_BODY   -1          // <F>: Free but belongs to larger block
#define VAL_ALLOCATED   -2          // <X>: Allocated

typedef struct frame {
    int val;                // Order (0~MAX_ORDER-1) 或 狀態 (<F>/<X>)
    int index;              // Frame 在陣列中的索引 (0 ~ Total Pages - 1)
    struct frame *next;     // Free List 指標
    struct frame *prev;
    int pool_id;            // 紀錄這一頁屬於哪個 Pool (若沒被 Pool 用則為 -1)
} frame_t;

// API
void buddy_init();
frame_t* buddy_allocate(int order); // 回傳分配到的 Frame Head
void buddy_free(frame_t* frame, int order); // 釋放

// 輔助與測試
void buddy_status();
void *frame_to_phys(frame_t* f);
frame_t* phys_to_frame(void* ptr);

#endif