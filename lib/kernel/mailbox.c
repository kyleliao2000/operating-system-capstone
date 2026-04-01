#include "mailbox.h"
#include "utils.h"
#include "lock.h"

int mailbox_call(uint8_t ch, volatile uint32_t *mailbox) {
    // Step 1: Combine message address (upper 28 bits) with channel number (lower 4 bits)
    // 注意：這裡將 mailbox 指標轉型為 unsigned long 確保是 64 位元運算，再轉回 unsigned int (32位元系統)
    uint32_t r = (((uint64_t)mailbox) & (~0xF)) | (ch & 0xF);

    // Step 2: Check if Mailbox 0 status register's full flag is set
    uint64_t flags = lock_irq();
    while (get32(MAILBOX_STATUS) & MAILBOX_FULL) {
        // 等待直到不滿
    }

    // Step 3: Write to Mailbox 1 Read/Write register
    put32(MAILBOX_WRITE, r);

    // Step 4: Check if Mailbox 0 status register's empty flag is set
    while (1) {
        while (get32(MAILBOX_STATUS) & MAILBOX_EMPTY) {
            // 等待直到有資料
        }

        // Step 5: Read from Mailbox 0 Read/Write register
        uint32_t data = get32(MAILBOX_READ);

        // Step 6: Check if the value is the same as you wrote in step 1
        if (r == data) {
            unlock_irq(flags);
            // 確認回應碼是否為成功
            return mailbox[1] == REQUEST_SUCCEED;
        }
    }
    unlock_irq(flags);
    return 0;
}