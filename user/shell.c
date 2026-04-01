// user/shell.c
#include "user_lib.h"

void main() {
    printf("\n--- Simple Shell ---\n");
    
    while(1) {
        printf("$ ");
        char cmd[64];
        gets(cmd, 64); // 等待使用者輸入

        // 簡單的 Parser：把字串切成 argv
        char *argv[10];
        int argc = 0;
        char *ptr = cmd;
        
        // 處理第一個 token (檔名)
        argv[argc++] = ptr; // 記錄開頭
        while (*ptr && *ptr != ' ') ptr++; // 往後找空格
        if (*ptr == ' ') { *ptr = '\0'; ptr++; } // 把空格變成結束字元 \0，游標移到下一格

        // 處理後續參數
        while (*ptr) {
            // 跳過空白(處理多個空白的情況)
            while (*ptr == ' ') ptr++;
            if (*ptr == '\0') break;
            
            // 記錄參數開始位置
            argv[argc++] = ptr;

            // 找下一個空白並切斷
            while (*ptr && *ptr != ' ') ptr++;
            if (*ptr == ' ') { *ptr = '\0'; ptr++; }
        }
        argv[argc] = 0; // NULL Terminator

        // 執行！
        // 如果 Kernel 沒有用 Buffer 備份，這裡讀到的 argv 內容
        // 很可能會在 exec 載入新程式碼的一瞬間被覆蓋成亂碼。
        printf("Executing: %s ...\n", argv[0]);
        int ret = exec(argv[0], argv);
        
        if (ret == -1) {
            printf("Command not found or execution failed.\n");
        }
    }
}