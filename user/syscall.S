.section ".text"
.global getpid
.global uart_read
.global uart_write
.global exec
.global fork
.global exit
.global mbox_call
.global kill        // 新的 kill (POSIX)
.global kill_legacy // 舊的 kill (Lab Basic)
.global signal
.global schedule

// 0: int getpid()
getpid:
    mov x8, 0
    svc 0
    ret

// 1: size_t uart_read(char buf[], size_t size)
uart_read:
    mov x8, 1
    svc 0
    ret

// 2: size_t uart_write(const char buf[], size_t size)
uart_write:
    mov x8, 2
    svc 0
    ret

// 3: int exec(const char *name, char *const argv[])
exec:
    mov x8, 3
    svc 0
    ret

// 4: int fork()
fork:
    mov x8, 4
    svc 0
    ret

// 5: void exit(int status)
exit:
    mov x8, 5
    svc 0
    ret

// 6: int mbox_call(unsigned char ch, unsigned int *mbox)
mbox_call:
    mov x8, 6
    svc 0
    ret

// 7: void kill(int pid)
kill_legacy:
    mov x8, 7
    svc 0
    ret

// 8: void signal(int signal, void (*handler)())
signal:
    mov x8, 8
    svc 0
    ret

// 9: void kill(int pid, int signal)
kill:
    mov x8, 9
    svc 0
    ret

// 11: void schedule()
schedule:
    mov x8, 11
    svc 0
    ret