#include <stdint.h>

// Syscall wrapper
void do_syscall(uint32_t eax, uint32_t ebx, uint32_t ecx, uint32_t edx) {
    __asm__ volatile("mov %0, %%ebx" : : "r"(ebx));
    __asm__ volatile("mov %0, %%ecx" : : "r"(ecx));
    __asm__ volatile("mov %0, %%edx" : : "r"(edx));
    __asm__ volatile("mov %0, %%eax" : : "r"(eax));
    __asm__ volatile("int $0x30");
}

void sys_puts(char *str, uint32_t len, uint32_t color) {
    do_syscall(6, (uint32_t)str, len, color);
}

void sys_get_keyboard(char *buf) {
    do_syscall(4, (uint32_t)buf, 0, 0);
}

void sys_exit_process(int32_t exit_code) {
    do_syscall(10, (uint32_t)exit_code, 0, 0);
    while(1) __asm__("hlt");
}

uint32_t strlen(const char *str) {
    uint32_t len = 0;
    while (str[len] != '\0') len++;
    return len;
}

int main(void) {
    char *message = "Hello World!\n";
    sys_puts(message, strlen(message), 0x0F);
    char key;
    sys_get_keyboard(&key);
    sys_exit_process(0);
    return 0;
}