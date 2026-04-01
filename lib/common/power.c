#include "power.h"
#include "utils.h" // 引用 utils 模組來使用 set()

#define PM_PASSWORD 0x5a000000
#define PM_RSTC     0x3F10001c
#define PM_WDOG     0x3F100024

void reset(int tick) {
    set(PM_RSTC, PM_PASSWORD | 0x20);  // full reset
    set(PM_WDOG, PM_PASSWORD | tick);  // watchdog tick
}

void cancel_reset() {
    set(PM_RSTC, PM_PASSWORD | 0);
    set(PM_WDOG, PM_PASSWORD | 0);
}