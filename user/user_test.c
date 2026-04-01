#include "user_lib.h"

// --- 定義 Mailbox 需要的常數 ---
#define GET_BOARD_REVISION  0x00010002
#define GET_ARM_MEMORY      0x00010005
#define REQUEST_CODE        0x00000000
#define REQUEST_SUCCEED     0x80000000
#define REQUEST_FAILED      0x80000001
#define TAG_REQUEST_CODE    0x00000000
#define END_TAG             0x00000000

void test_board_revision() {
    printf("Testing Board Revision...\n");

    volatile unsigned int __attribute__((aligned(16))) mbox[8];

    // 填寫 Header
    mbox[0] = 7 * 4;
    mbox[1] = REQUEST_CODE;

    // 填寫 Tag
    mbox[2] = GET_BOARD_REVISION;
    mbox[3] = 4;
    mbox[4] = TAG_REQUEST_CODE;
    mbox[5] = 0;
    
    // 填寫 End Tag
    mbox[6] = END_TAG;

    // 呼叫 System Call (Channel 8)
    // 這裡我們傳入 mbox 陣列的位址，Kernel 會幫我們轉交給 GPU
    if (mbox_call(8, (unsigned int *)mbox)) {
        printf("Board Revision: 0x%x\n", mbox[5]);
    } else {
        printf("Mailbox Call Failed!\n");
    }
}

void test_arm_memory() {
    printf("Testing ARM Memory...\n");

    volatile unsigned int __attribute__((aligned(16))) mbox[8];

    // Header
    mbox[0] = 8 * 4;
    mbox[1] = REQUEST_CODE;

    // Tag
    mbox[2] = GET_ARM_MEMORY;
    mbox[3] = 8;
    mbox[4] = TAG_REQUEST_CODE;
    mbox[5] = 0;
    mbox[6] = 0;

    // End
    mbox[7] = END_TAG;

    // System Call
    if (mbox_call(8, (unsigned int *)mbox)) {
        printf("ARM Memory Base: 0x%x\n", mbox[5]);
        printf("ARM Memory Size: 0x%x\n", mbox[6]);
    } else {
        printf("Mailbox Call Failed!\n");
    }
}

void test_uart_io() {
    printf("--------------------\n");
    printf("Testing UART I/O (Type something and press Enter):\n");
    printf("> ");
    
    char buffer[64];
    gets(buffer, 64);
    
    printf("You typed: %s\n", buffer);
}

int main() {
    int pid = getpid();
    printf("====================\n");
    printf("User Process Started (PID: %d)\n", pid);
    printf("====================\n");

    test_board_revision();
    test_arm_memory();

    test_uart_io();

    printf("====================\n");
    printf("Test Finished. Exiting...\n");
    
    return 0;
}