#include <stdint.h>

static inline void do_syscall(uint32_t eax, uint32_t ebx, uint32_t ecx, uint32_t edx) {
    __asm__ volatile("int $0x30" : : "a"(eax), "b"(ebx), "c"(ecx), "d"(edx) : "memory");
}

static inline void sys_get_time(uint8_t *h, uint8_t *m, uint8_t *s) {
    do_syscall(14, (uint32_t)h, (uint32_t)m, (uint32_t)s);
}

static inline void sys_put_char_at(uint8_t r, uint8_t c, char ch, uint8_t color) {
    uint32_t val = (uint32_t)ch | ((uint32_t)color << 8);
    do_syscall(16, (uint32_t)r, (uint32_t)c, val);
}

int main(void) {    
    uint8_t h, m, s;
    char buf[9];

    uint8_t row = 24; 
    uint8_t col_start = 71; 
    uint8_t color = 0x0B; 

    while (1) {
        sys_get_time(&h, &m, &s);

        buf[0] = '0' + (h / 10);
        buf[1] = '0' + (h % 10);
        buf[2] = ':';
        buf[3] = '0' + (m / 10);
        buf[4] = '0' + (m % 10);
        buf[5] = ':';
        buf[6] = '0' + (s / 10);
        buf[7] = '0' + (s % 10);

        for (int i = 0; i < 8; i++) {
            sys_put_char_at(row, col_start + i, buf[i], color);
        }

        for (volatile uint32_t i = 0; i < 5000000; i++);
    }
}
