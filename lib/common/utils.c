#include "utils.h"
#include "types.h"

void set(uint64_t addr, uint32_t value) {
    // 透過 volatile 確保寫入動作不會被編譯器優化掉
    volatile uint32_t* point = (uint32_t*)addr;
    *point = value;
}

// 輔助函式：計算 4-byte Alignment (若 align 為 4)
// 如果目前的位址/長度不是 4 的倍數，補足到下一個 4 的倍數
// 例如: 輸入 13 -> 回傳 16; 輸入 12 -> 回傳 12
uint64_t align_up(uint64_t n, uint64_t align) {
    return (n + align - 1) & (~(align - 1));
}

size_t strlen(const char *str) {
    const char *s = str;
    
    // 一直往後指，直到指標指向的內容是 '\0' (數值為 0)
    while (*s) {
        s++;
    }
    
    // 目前位址 - 起始位址 = 長度
    return s - str;
}

void strcpy(char *dest, const char *src) {
    while (*src) {
        *dest++ = *src++;
    }
    *dest = '\0';
}

// 將記憶體 s 開始的 n 個 byte，設定為值 c
void *memset(void *s, int c, size_t n) {
    // 我們將指標轉型為 unsigned char *，以便一個 byte 一個 byte 操作
    unsigned char *p = (unsigned char *)s;
    
    // 雖然參數 c 是 int，但在 memset 中只會取最低的 8 bits (1 byte)
    unsigned char val = (unsigned char)c;

    // 迴圈 n 次，填入數值
    while (n > 0) {
        *p = val;
        p++;
        n--;
    }
    
    // 標準 memset 需要回傳原本的指標 s
    return s;
}

void *memcpy(void *dest, const void *src, size_t n) {
    char *d = (char *)dest;
    const char *s = (const char *)src;
    while (n--) {
        *d++ = *s++;
    }
    return dest;
}