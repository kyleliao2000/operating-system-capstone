// user/arg_test.c
#include "user_lib.h"

int main(int argc, char **argv) {
    printf("\n[Arg_Test] Started!\n");
    printf("------------------------\n");
    
    // 驗證 argc
    printf("argc = %d\n", argc);

    // 驗證 argv 內容
    for (int i = 0; i < argc; i++) {
        // 印出 argv[i] 的位址 (確認是指向 Stack) 和內容
        printf("argv[%d] (@0x%x) = %s\n", i, (unsigned long)argv[i], argv[i]);
    }

    // 驗證 Stack Alignment
    unsigned long sp = get_sp();

    printf("------------------------\n");
    printf("Current SP: 0x%x\n", sp);
    
    printf("------------------------\n");
    printf("[Arg_Test] Finished.\n");
    return 0;
}