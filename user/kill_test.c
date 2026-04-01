#include "user_lib.h"

int main() {
    printf("\n[Kill Test] Start\n");
    
    int pid = fork();
    
    if (pid == 0) {
        // --- Child 的回合 ---
        printf("Child (pid %d) is running... I am alive!\n", getpid());
        
        // 關鍵：Child 必須主動讓出 CPU，Parent 才有機會執行下一行 (kill)
        // 如果這裡寫 while(1); 系統就會卡死在 Child
        printf("Child yielding CPU back to Parent...\n");
        schedule(); 
        
        // 理論上 Child 會死在上面那行之後，因為 Parent 會把它 kill 掉
        // 如果印出這行，代表 kill 失敗了
        printf("Child: I am still alive? This is wrong.\n");
        
        while(1); // 防止錯誤發生時亂跑
    } else {
        // --- Parent 的回合 ---
        printf("Parent (pid %d) created child %d.\n", getpid(), pid);
        
        // 關鍵：Parent 主動讓出 CPU，讓 Child 有機會跑起來印訊息
        printf("Parent yielding CPU to allow Child to run...\n");
        schedule();
        
        // Parent 醒來 (代表 Child 已經把球丟回來了)
        printf("Parent is back. Killing child %d...\n", pid);
        kill_legacy(pid);
        
        printf("Parent exiting.\n");
    }
    
    return 0;
}