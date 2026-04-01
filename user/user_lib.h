#ifndef USER_LIB_H
#define USER_LIB_H

#include "user_types.h"

// System Calls (Assembly Wrappers)
int getpid();
size_t uart_read(char buf[], size_t size);
size_t uart_write(const char buf[], size_t size);
int exec(const char *name, char *const argv[]);
int fork();
void exit(int status);
int mbox_call(unsigned char ch, unsigned int *mbox);
void kill_legacy(int pid); // 對應 svc 7
void kill(int pid, int signal); // 對應 svc 9
void schedule();
void signal(int signal, void (*handler)());

unsigned long get_sp(void);

// Library Functions (C Implementation)
void printf(char *fmt, ...);
char *gets(char *buf, int max_len);

#endif