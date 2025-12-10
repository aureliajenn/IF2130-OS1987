// src/hello-world.c - SIMPLE VERSION (prints and exits)
#include <stdint.h>

// Syscall wrapper
void do_syscall(uint32_t eax, uint32_t ebx, uint32_t ecx, uint32_t edx) {
    __asm__ volatile(
        "int $0x30"
        :
        : "a"(eax), "b"(ebx), "c"(ecx), "d"(edx)
        : "memory"
    );
}

uint32_t strlen(const char *str) {
    uint32_t len = 0;
    while (str[len] != '\0') len++;
    return len;
}

void sys_puts(char *str, uint32_t len, uint32_t color) {
    do_syscall(6, (uint32_t)str, len, color);
}

void sys_exit_process(int32_t exit_code) {
    do_syscall(10, (uint32_t)exit_code, 0, 0);
    while(1);
}

int main(void) {
    // Just print hello and exit - don't clear screen!
    char msg[] = "\n[HELLO] Hello World from user process!\n";
    sys_puts(msg, strlen(msg), 0x0E);  // Yellow text
    
    char msg2[] = "[HELLO] Process exiting now...\n\n";
    sys_puts(msg2, strlen(msg2), 0x0A);  // Green text
    
    sys_exit_process(0);
    
    return 0;
}
