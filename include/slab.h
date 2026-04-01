#ifndef SLAB_H
#define SLAB_H

#include "types.h"

// 定義支援的 Pool 種類數量
#define POOL_COUNT 9

typedef struct chunk {
    struct chunk *next; // 指向下一塊 Free Chunk
} chunk_t;

typedef struct {
    uint32_t slot_size; // 這個 Pool 專門存多大的東西 (e.g., 16, 32)
    chunk_t *free_list; // Free Chunk 鏈結串列的頭
} object_pool_t;

void slab_init();
void *kmalloc(uint64_t size);
void kfree(void *ptr);

// 測試用
void slab_status();

#endif