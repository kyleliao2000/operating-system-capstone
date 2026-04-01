#include "user_lib.h"

// 定義我們要用的訊號編號 (除了 9 是保留給 SIGKILL)
#define SIG_TEST 10 

// 簡單的延遲函式 (Busy Wait)
void delay(int count) {
    for (volatile int i = 0; i < count; i++);
}

// 這是我們自定義的訊號處理函式
// 執行時，它是在 User Mode
void my_signal_handler() {
    printf("\r\n[Handler] Caught Signal %d!\n", SIG_TEST);
    printf("[Handler] Context saved correctly? If you see this, yes.\n");
    printf("[Handler] Returning to main loop now...\n");
}

int main() {
    printf("\n--- POSIX Signal Test ---\n");

    int pid = fork();

    if (pid == 0) {
        // ============================
        // Child Process (Receiver)
        // ============================
        int my_pid = getpid();
        printf("Child (PID %d) started.\n", my_pid);

        // 1. 註冊 Handler
        printf("Child: Registering signal handler for Signal %d...\n", SIG_TEST);
        signal(SIG_TEST, my_signal_handler);

        // 2. 進入工作迴圈
        int counter = 0;
        while (1) {
            printf("Child running... (cnt: %d)\n", counter++);
            delay(10000000); // 模擬耗時工作，讓 Parent 有機會插手
        }
    } 
    else {
        // ============================
        // Parent Process (Sender)
        // ============================
        printf("Parent (PID %d) created Child %d.\n", getpid(), pid);

        // 1. 等待一下，確保 Child 已經跑起來並註冊好 Handler
        printf("Parent: Waiting for Child to initialize...\n");
        delay(20000000);

        // 2. 發送測試訊號 (應該觸發 Handler)
        printf("\nParent: Sending Signal %d to Child...\n", SIG_TEST);
        kill(pid, SIG_TEST);

        // 3. 再等一下，讓 Child 有時間執行 Handler 並回到迴圈
        // 這是驗證 sigreturn 是否成功的關鍵
        delay(20000000);

        // 4. 發送 SIGKILL (應該強制殺死 Child)
        printf("\nParent: Sending SIGKILL (9) to Child...\n");
        kill(pid, 9);

        // 5. Parent 結束
        printf("Parent: Exiting.\n");
        exit(0);
    }

    return 0;
}