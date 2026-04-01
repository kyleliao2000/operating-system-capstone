#ifndef UTILS_H
#define UTILS_H

#include "types.h"

// 將 32-bit 數值寫入指定的 64-bit 位址
void set(uint64_t addr, uint32_t value);

// 告訴 C 語言這些函式是在外部定義的 (Assembly 中)
extern void put32(uint64_t addr, uint32_t val);
extern uint32_t get32(uint64_t addr);
extern void delay(uint64_t count);
extern uint32_t get_current_el(void);

extern void jump_to_el0(void *start_address, void *stack_ptr);

extern void core_timer_enable();
extern void core_timer_disable();
extern uint64_t get_cntfrq_el0();
extern uint64_t get_cntpct_el0();
extern void set_cntp_tval_el0(uint64_t val);
extern void set_cntp_cval_el0(uint64_t val);

uint64_t align_up(uint64_t n, uint64_t align);

size_t strlen(const char *str);
void strcpy(char *dest, const char *src);
void *memset(void *s, int c, size_t n);
void *memcpy(void *dest, const void *src, size_t n);

#endif