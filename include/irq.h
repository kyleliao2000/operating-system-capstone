#ifndef IRQ_H
#define IRQ_H

#include "base.h"

// GPU Interrupts (Second Level)
#define IRQ_PENDING_1       (MMIO_BASE + 0x0000b204)
#define ENABLE_IRQS_1       (MMIO_BASE + 0x0000b210)
#define DISABLE_IRQS_1      (MMIO_BASE + 0x0000b21c)

// Bit 29 in Enable IRQs 1 corresponds to Aux Interrupt (Mini UART)
#define SYSTEM_TIMER_IRQ_1  (1 << 1)
#define AUX_IRQ             (1 << 29)

// AUX Base: 0x3F215000
#define AUX_IRQ_REG     (MMIO_BASE + 0x00215000)

#endif