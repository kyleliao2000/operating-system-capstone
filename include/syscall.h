#ifndef SYSCALL_H
#define SYSCALL_H

#include "types.h"

#define USER_PROGRAM_ADDR 0x10000000

typedef struct trap_frame {
    uint64_t x[30];      // x0-x29
    uint64_t x30;        // Link Register
    uint64_t spsr_el1;   // Saved Program Status Register
    uint64_t elr_el1;    // Exception Link Register (User PC)
    uint64_t sp_el0;     // User Stack Pointer
} trap_frame_t;

void syscall_router(trap_frame_t *tf);

#endif