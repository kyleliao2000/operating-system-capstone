#ifndef UART_H
#define UART_H

#include "types.h"

// 函式原型宣告 (Function Prototypes)
void uart_init();
void uart_putc(char c);
void uart_putc_async(char c);
char uart_getc();
char uart_getc_async();
void uart_puts(char *s);
void uart_puts_async(char *str);
int compare_str(char *s1, char *s2);
int compare_str_len(char *s1, char *s2, int n);
void uart_read_line(char *buffer);
void uart_read_line_async(char *buffer);
void uart_hex(uint32_t d);
void uart_hex_async(uint32_t d);
void uart_hex_64(uint64_t d);
void uart_hex_64_async(uint64_t d);
void uart_dec(uint64_t n);
void uart_dec_async(uint64_t n);
void uart_ptr(uint64_t n);
void uart_flush();
void uart_drain_output_queue();
void uart_enable_interrupt();
void uart_disable_interrupt();
void uart_enable_rx_interrupt();
void uart_disable_rx_interrupt();
void uart_enable_tx_interrupt();
void uart_disable_tx_interrupt();
void uart_rx_task(void *arg);
void uart_handler();

#endif