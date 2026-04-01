#include "user_lib.h"

int main() {
    printf("\n[Fork Test] Start\n");
    
    printf("Before fork, pid = %d\n", getpid());
    
    int cnt = 1;
    int ret = fork();
    
    if (ret == 0) {
        // Child
        printf("I am Child! (pid = %d), cnt = %d\n", getpid(), cnt);
        printf("Child increments cnt...\n");
        cnt++;
        printf("Child cnt = %d (addr: 0x%x)\n", cnt, &cnt);
        
        // Child exit
        exit(0);
    } else {
        // Parent
        printf("I am Parent! (pid = %d), child = %d\n", getpid(), ret);
        printf("Parent waits...\n");
        printf("Parent cnt = %d (should be 1) (addr: 0x%x)\n", cnt, &cnt);
    }
    
    return 0;
}