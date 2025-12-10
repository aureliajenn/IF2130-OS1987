#include <stdint.h>
#include <stdbool.h>

#define MAX_FRAME_SIZE 2048
#define TARGET_FPS 12
#define FRAME_DELAY_MS (1000 / TARGET_FPS)

// Syscall wrappers
void do_syscall(uint32_t eax, uint32_t ebx, uint32_t ecx, uint32_t edx) {
    __asm__ volatile("mov %0, %%ebx" : : "r"(ebx));
    __asm__ volatile("mov %0, %%ecx" : : "r"(ecx));
    __asm__ volatile("mov %0, %%edx" : : "r"(edx));
    __asm__ volatile("mov %0, %%eax" : : "r"(eax));
    __asm__ volatile("int $0x30");
}

void sys_get_keyboard(char *buf) {
    do_syscall(4, (uint32_t)buf, 0, 0);
}

void sys_puts(char *str, uint32_t len, uint32_t color) {
    do_syscall(6, (uint32_t)str, len, color);
}

void sys_clear_screen(void) {
    do_syscall(9, 0, 0, 0);
}

void sys_move_cursor(uint32_t row, uint32_t col) {
    do_syscall(8, row, col, 0);
}

void sys_exit_process(int32_t exit_code) {
    do_syscall(10, (uint32_t)exit_code, 0, 0);
    while(1) __asm__("hlt");
}

// Simple delay function (busy wait)
void delay_ms(uint32_t ms) {
    volatile uint32_t count = ms * 50000;
    while(count--) {
        __asm__("nop");
    }
}

// Check if keyboard has input (non-blocking)
bool check_keyboard_input(void) {
    char c = 0;
    sys_get_keyboard(&c);
    return (c == 3 || c == 27); // Ctrl+C or ESC
}

// Embedded Bad Apple data - PLACEHOLDER
// You'll generate this with a script
#include "bad_apple_data.h"

// Parse and display a single frame
void display_frame(char *frame_data, uint32_t frame_len) {
    sys_move_cursor(0, 0);
    
    uint32_t line_count = 0;
    
    for (uint32_t i = 0; i < frame_len; i++) {
        char c = frame_data[i];
        
        if (c == '\n') {
            line_count++;
            if (line_count < 25) {
                sys_move_cursor(line_count, 0);
            }
        } else if (c != '\0') {
            sys_puts(&frame_data[i], 1, 0x0F);
        }
    }
}

// Find next frame delimiter in buffer
int32_t find_next_frame(char *buffer, uint32_t start_pos, uint32_t buffer_size, 
                        uint32_t *frame_start, uint32_t *frame_end) {
    char delimiter[12] = "\n--FRAME--\n";
    uint32_t delim_len = 11;
    
    if (start_pos == 0) {
        *frame_start = 0;
        
        for (uint32_t i = 0; i < buffer_size - delim_len; i++) {
            bool match = true;
            for (uint32_t j = 0; j < delim_len; j++) {
                if (buffer[i + j] != delimiter[j]) {
                    match = false;
                    break;
                }
            }
            if (match) {
                *frame_end = i;
                return 0;
            }
        }
        *frame_end = buffer_size;
        return 0;
    }
    
    *frame_start = start_pos + delim_len;
    
    if (*frame_start >= buffer_size) {
        return -1;
    }
    
    for (uint32_t i = *frame_start; i < buffer_size - delim_len; i++) {
        bool match = true;
        for (uint32_t j = 0; j < delim_len; j++) {
            if (buffer[i + j] != delimiter[j]) {
                match = false;
                break;
            }
        }
        if (match) {
            *frame_end = i;
            return 0;
        }
    }
    
    *frame_end = buffer_size;
    return 0;
}

int main(void) {
    static char msg1[] = "Bad Apple - Embedded Version\n";
    static char msg2[] = "Press Ctrl+C or ESC to stop\n\n";
    static char msg3[] = "Bad Apple finished!\n";
    static char msg4[] = "Playback stopped by user\n";
    static char msg5[] = "Frames displayed: ";
    static char msg6[] = "\n\nPress any key to exit...\n";
    
    sys_clear_screen();
    sys_move_cursor(0, 0);
    
    sys_puts(msg1, 30, 0x0E);
    sys_puts(msg2, 30, 0x07);
    
    delay_ms(1000);
    sys_clear_screen();
    
    // Use embedded data
    char *video_buffer = BAD_APPLE_DATA;
    uint32_t file_size = BAD_APPLE_SIZE;
    
    // Play video
    uint32_t current_pos = 0;
    uint32_t frame_count = 0;
    bool playing = true;
    
    while (playing && current_pos < file_size) {
        uint32_t frame_start, frame_end;
        
        if (find_next_frame(video_buffer, current_pos, file_size, &frame_start, &frame_end) != 0) {
            break;
        }
        
        if (check_keyboard_input()) {
            playing = false;
            break;
        }
        
        uint32_t frame_len = frame_end - frame_start;
        if (frame_len > 0 && frame_len < MAX_FRAME_SIZE) {
            display_frame(&video_buffer[frame_start], frame_len);
            frame_count++;
        }
        
        current_pos = frame_end;
        delay_ms(FRAME_DELAY_MS);
    }
    
    sys_clear_screen();
    sys_move_cursor(0, 0);
    
    if (playing) {
        sys_puts(msg3, 20, 0x0A);
    } else {
        sys_puts(msg4, 25, 0x0E);
    }
    
    sys_puts(msg5, 18, 0x0F);
    
    // Number to string
    char num_str[12];
    uint32_t temp = frame_count;
    int pos = 0;
    
    if (temp == 0) {
        num_str[pos++] = '0';
    } else {
        char rev[12];
        int rev_pos = 0;
        while (temp > 0) {
            rev[rev_pos++] = '0' + (temp % 10);
            temp /= 10;
        }
        for (int i = rev_pos - 1; i >= 0; i--) {
            num_str[pos++] = rev[i];
        }
    }
    num_str[pos] = '\0';
    
    sys_puts(num_str, pos, 0x0F);
    sys_puts(msg6, 26, 0x0F);
    
    char c;
    sys_get_keyboard(&c);
    
    sys_exit_process(0);
    return 0;
}