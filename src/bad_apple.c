// src/bad_apple.c - Bad Apple ASCII Video Player
// Runs as foreground process, supports Ctrl+C/ESC to stop

#include <stdint.h>
#include <stdbool.h>

// Define NULL if not defined
#ifndef NULL
#define NULL ((void*)0)
#endif

#define TARGET_FPS 15
#define FRAME_WIDTH 60
#define FRAME_HEIGHT 20

// ============================================================
// Syscall wrappers
// ============================================================

void do_syscall(uint32_t eax, uint32_t ebx, uint32_t ecx, uint32_t edx) {
    __asm__ volatile(
        "int $0x30"
        :
        : "a"(eax), "b"(ebx), "c"(ecx), "d"(edx)
        : "memory"
    );
}

void sys_get_keyboard(char *buf) {
    do_syscall(4, (uint32_t)buf, 0, 0);
}

void sys_putchar(char c, uint32_t color) {
    do_syscall(5, (uint32_t)c, color, 0);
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

// ============================================================
// Utility functions
// ============================================================

uint32_t my_strlen(const char *str) {
    uint32_t len = 0;
    while (str[len]) len++;
    return len;
}

void int_to_str(uint32_t num, char *str) {
    if (num == 0) {
        str[0] = '0';
        str[1] = '\0';
        return;
    }
    char temp[12];
    int i = 0;
    while (num > 0) {
        temp[i++] = '0' + (num % 10);
        num /= 10;
    }
    int j = 0;
    while (i > 0) {
        str[j++] = temp[--i];
    }
    str[j] = '\0';
}

// Busy-wait delay (calibrate for ~15 FPS)
void delay_frame(void) {
    // Adjust this value for your system to get ~15 FPS
    // Higher = slower, Lower = faster
    volatile uint32_t count = 12500000;
    while (count--) {
        __asm__ volatile("nop");
    }
}

// Check for Ctrl+C (ASCII 3) or ESC (ASCII 27) or 'q'
bool check_stop_input(void) {
    char c = 0;
    sys_get_keyboard(&c);
    return (c == 3 || c == 27 || c == 'q' || c == 'Q');
}

#include "bad_apple_data.h"


const char* find_frame(uint32_t frame_num) {
    const char *ptr = BAD_APPLE_DATA;
    const char *end = BAD_APPLE_DATA + BAD_APPLE_SIZE;
    uint32_t current_frame = 0;
    
    // Frame 0 starts at beginning
    if (frame_num == 0) {
        return ptr;
    }
    
    // Search for frame delimiters
    while (ptr < end - 10) {
        // Look for "\n--FRAME--\n"
        if (ptr[0] == '\n' && ptr[1] == '-' && ptr[2] == '-' &&
            ptr[3] == 'F' && ptr[4] == 'R' && ptr[5] == 'A' &&
            ptr[6] == 'M' && ptr[7] == 'E' && ptr[8] == '-' &&
            ptr[9] == '-' && ptr[10] == '\n') {
            
            current_frame++;
            if (current_frame == frame_num) {
                return ptr + 11; // Skip past delimiter
            }
            ptr += 11;
        } else {
            ptr++;
        }
    }
    
    return 0; // Frame not found
}

// Get frame length (until next delimiter or end)
uint32_t get_frame_length(const char *frame_start) {
    const char *ptr = frame_start;
    const char *end = BAD_APPLE_DATA + BAD_APPLE_SIZE;
    
    while (ptr < end - 10) {
        // Check for delimiter
        if (ptr[0] == '\n' && ptr[1] == '-' && ptr[2] == '-' &&
            ptr[3] == 'F' && ptr[4] == 'R' && ptr[5] == 'A' &&
            ptr[6] == 'M' && ptr[7] == 'E' && ptr[8] == '-' &&
            ptr[9] == '-') {
            return ptr - frame_start;
        }
        ptr++;
    }
    
    return end - frame_start;
}

// Display a single frame efficiently
void display_frame(const char *frame_data, uint32_t frame_len) {
    uint32_t row = 0;
    uint32_t col = 0;
    
    sys_move_cursor(0, 0);
    
    for (uint32_t i = 0; i < frame_len && row < FRAME_HEIGHT; i++) {
        char c = frame_data[i];
        
        if (c == '\n') {
            // Clear rest of line if needed
            while (col < FRAME_WIDTH) {
                sys_putchar(' ', 0x0F);
                col++;
            }
            row++;
            col = 0;
            if (row < FRAME_HEIGHT) {
                sys_move_cursor(row, 0);
            }
        } else if (c != '\0' && c != '\r') {
            sys_putchar(c, 0x0F);
            col++;
        }
    }
    
    // Fill remaining rows if frame is short
    while (row < FRAME_HEIGHT) {
        sys_move_cursor(row, 0);
        for (uint32_t c = 0; c < FRAME_WIDTH; c++) {
            sys_putchar(' ', 0x0F);
        }
        row++;
    }
}

// Count total frames
uint32_t count_total_frames(void) {
    uint32_t count = 1; // At least 1 frame
    const char *ptr = BAD_APPLE_DATA;
    const char *end = BAD_APPLE_DATA + BAD_APPLE_SIZE;
    
    while (ptr < end - 10) {
        if (ptr[0] == '\n' && ptr[1] == '-' && ptr[2] == '-' &&
            ptr[3] == 'F' && ptr[4] == 'R' && ptr[5] == 'A' &&
            ptr[6] == 'M' && ptr[7] == 'E' && ptr[8] == '-' &&
            ptr[9] == '-' && ptr[10] == '\n') {
            count++;
            ptr += 11;
        } else {
            ptr++;
        }
    }
    
    return count;
}

int main(void) {
    char msg_title[] = "=== BAD APPLE!! ===";
    char msg_info[] = "Press Ctrl+C, ESC, or Q to stop";
    char msg_loading[] = "Loading frames...";
    char msg_playing[] = "Playing at ~15 FPS";
    char msg_done[] = "Playback complete!";
    char msg_stopped[] = "Stopped by user";
    char msg_frames[] = "Frames played: ";
    char msg_total[] = " / ";
    char msg_exit[] = "\n\nPress any key to exit...";
    
    // Show title screen
    sys_clear_screen();
    sys_move_cursor(8, 20);
    sys_puts(msg_title, my_strlen(msg_title), 0x0E);
    
    sys_move_cursor(10, 14);
    sys_puts(msg_info, my_strlen(msg_info), 0x07);
    
    sys_move_cursor(12, 21);
    sys_puts(msg_loading, my_strlen(msg_loading), 0x0A);
    
    // Count frames
    uint32_t total_frames = count_total_frames();
    
    sys_move_cursor(13, 20);
    sys_puts(msg_playing, my_strlen(msg_playing), 0x0B);
    
    // Wait a moment
    for (volatile uint32_t i = 0; i < 30000000; i++);
    
    sys_clear_screen();
    
    // Main playback loop
    uint32_t frame_num = 0;
    bool stopped = false;
    
    while (frame_num < total_frames) {
        // Check for stop input
        if (check_stop_input()) {
            stopped = true;
            break;
        }
        
        // Find and display frame
        const char *frame = find_frame(frame_num);
        if (frame == 0) {
            break;
        }
        
        uint32_t frame_len = get_frame_length(frame);
        display_frame(frame, frame_len);
        
        // Show frame counter in corner
        sys_move_cursor(FRAME_HEIGHT, 0);
        char num_str[12];
        int_to_str(frame_num + 1, num_str);
        sys_puts(num_str, my_strlen(num_str), 0x08);
        sys_putchar('/', 0x08);
        int_to_str(total_frames, num_str);
        sys_puts(num_str, my_strlen(num_str), 0x08);
        sys_puts("   ", 3, 0x08);
        
        frame_num++;
        
        // Frame delay for ~15 FPS
        delay_frame();
    }
    
    // Show end screen
    sys_clear_screen();
    sys_move_cursor(8, 20);
    
    if (stopped) {
        sys_puts(msg_stopped, my_strlen(msg_stopped), 0x0E);
    } else {
        sys_puts(msg_done, my_strlen(msg_done), 0x0A);
    }
    
    sys_move_cursor(10, 15);
    sys_puts(msg_frames, my_strlen(msg_frames), 0x0F);
    
    char num_str[12];
    int_to_str(frame_num, num_str);
    sys_puts(num_str, my_strlen(num_str), 0x0F);
    
    sys_puts(msg_total, my_strlen(msg_total), 0x0F);
    
    int_to_str(total_frames, num_str);
    sys_puts(num_str, my_strlen(num_str), 0x0F);
    
    sys_move_cursor(12, 12);
    sys_puts(msg_exit, my_strlen(msg_exit), 0x07);
    
    // Wait for key
    char c = 0;
    while (c == 0) {
        sys_get_keyboard(&c);
        for (volatile uint32_t i = 0; i < 100000; i++);
    }
    
    sys_clear_screen();
    sys_exit_process(0);
    
    return 0;
}