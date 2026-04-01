#include "user_lib.h"
#include <stdarg.h> // 需要 GCC 內建的 va_list, va_start

// 輔助函式：整數轉字串 (10進位)
// 回傳寫入了幾個字元
unsigned int itoa(char *dst, int val) {
    char buffer[20];
    int idx = 0;
    if (val == 0) {
        *dst = '0';
        return 1;
    }
    
    if (val < 0) {
        *dst++ = '-';
        val = -val; // 這裡簡單處理，注意 INT_MIN 可能溢位
    }

    while (val > 0) {
        buffer[idx++] = (val % 10) + '0';
        val /= 10;
    }

    // 反轉
    for (int i = 0; i < idx; i++) {
        dst[i] = buffer[idx - 1 - i];
    }
    return idx;
}

// 輔助函式：整數轉字串 (16進位)
unsigned int xtoa(char *dst, unsigned long val) {
    char buffer[20];
    int idx = 0;
    if (val == 0) {
        *dst = '0';
        return 1;
    }

    while (val > 0) {
        int d = val % 16;
        if (d < 10) buffer[idx++] = d + '0';
        else buffer[idx++] = d - 10 + 'A';
        val /= 16;
    }

    for (int i = 0; i < idx; i++) {
        dst[i] = buffer[idx - 1 - i];
    }
    return idx;
}

// 核心格式化函式
// 將 fmt 格式化後的結果寫入 dst，不包含 \0
unsigned int vsprintf(char *dst, char *fmt, va_list args) {
    char *start = dst;

    while (*fmt) {
        if (*fmt == '%') {
            fmt++; // 跳過 %
            if (*fmt == 'd') {
                int val = va_arg(args, int);
                dst += itoa(dst, val);
            } 
            else if (*fmt == 'x') {
                unsigned long val = va_arg(args, unsigned long);
                dst += xtoa(dst, val);
            }
            else if (*fmt == 's') {
                char *s = va_arg(args, char *);
                while (*s) {
                    *dst++ = *s++;
                }
            }
            else if (*fmt == '%') {
                *dst++ = '%';
            }
        } else {
            *dst++ = *fmt;
        }
        fmt++;
    }
    *dst = '\0'; // 補上結尾 (雖然 uart_write 不一定需要)
    return dst - start;
}

#define MAX_PRINT_BUF 256

void printf(char *fmt, ...) {
    char buf[MAX_PRINT_BUF];
    
    va_list args;
    va_start(args, fmt);
    
    // 格式化到 Buffer
    unsigned int len = vsprintf(buf, fmt, args);
    
    va_end(args);

    // 呼叫 System Call 輸出
    uart_write(buf, len);
}

// 讀取一行輸入
// 簡單實作：一個字一個字讀，直到遇到換行
char *gets(char *buf, int max_len) {
    int i = 0;
    char c;
    
    while (i < max_len - 1) {
        // 呼叫 System Call 讀取 1 byte
        uart_read(&c, 1);
        
        // 處理換行 (Enter)
        if (c == '\r' || c == '\n') {
            uart_write("\r\n", 2); // Echo 換行給使用者看
            break;
        }
        // 處理 Backspace
        else if (c == 8 || c == 127) {
            if (i > 0) {
                i--;
                // 在畫面上刪除最後一個字：退格 -> 空白 -> 退格
                uart_write("\b \b", 3);
            }
        }
        // 處理一般字元
        else {
            buf[i++] = c;
            uart_write(&c, 1); // Echo 回傳給使用者看見自己打了什麼
        }
    }
    
    buf[i] = '\0'; // 補上結尾
    return buf;
}