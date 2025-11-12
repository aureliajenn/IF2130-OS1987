#include <stdint.h>
#include <stdbool.h>
#include "header/stdlib/string.h"
#include "header/cpu/gdt.h"
#include "header/kernel-entrypoint.h"
#include "header/text/framebuffer.h"
#include "header/text/kernel_text.h"
#include "header/driver/keyboard.h"
#include "header/cpu/interrupt.h"
#include "header/cpu/idt.h"
#include "header/driver/disk.h"
#include "header/filesystem/ext2.h"
#include "header/memory/paging.h"

uint8_t current_row = 0;
uint8_t current_col = 0;

extern struct EXT2Inode get_inode(uint32_t inode);
extern void read_blocks(void *ptr, uint32_t block_number, uint8_t block_count);

uint32_t find_entry_inode(struct EXT2DriverRequest* request, bool *is_valid_file);

// Simple keyboard test mode
void test_keyboard_mode(void) {
    puts("=== Keyboard Test Mode ===\n", 27, 0x0B);
    puts("Type anything. Press ESC to try loading shell.\n", 49, 0x07);
    puts("Press F1 to stay in test mode forever.\n\n", 41, 0x07);
    
    keyboard_state_activate();
    bool forever_mode = false;
    
    while (true) {
        char c;
        get_keyboard_buffer(&c);
        
        if (c != 0) {
            // ESC key (0x1B) - try to load shell
            if (c == 0x1B && !forever_mode) {
                puts("\n\nAttempting to load shell...\n", 30, 0x0E);
                break;
            }
            // F1 key - stay in test mode
            else if (c == 0x3B) {
                forever_mode = true;
                puts("\n[Test mode locked - will not exit]\n", 37, 0x0C);
            }
            // Backspace
            else if (c == '\b') {
                putchar('\b', 0x0F);
            }
            // Enter
            else if (c == '\n') {
                putchar('\n', 0x0F);
            }
            // Normal character
            else if (c >= 32 && c <= 126) {
                putchar(c, 0x0F);
            }
        }
    }
}

// Check if shell exists in filesystem
bool check_shell_exists(void) {
    struct BlockBuffer dir_buffer[16];
    struct EXT2DriverRequest dir_request = {
        .buf = dir_buffer,
        .parent_inode = 2, // Root directory
        .buffer_size = BLOCK_SIZE * 16,
    };
    
    int8_t retcode = read_directory(&dir_request);
    if (retcode != 0) {
        return false;
    }
    
    // Search for shell in root directory
    for (uint32_t i = 0; i < 16 * BLOCK_SIZE / sizeof(struct EXT2DirectoryEntry); i++) {
        struct EXT2DirectoryEntry *entry = (struct EXT2DirectoryEntry *)((char *)dir_buffer + i * sizeof(struct EXT2DirectoryEntry));
        if (entry->inode != 0) {
            if (entry->name_len == 5 && 
                entry->name[0] == 's' && 
                entry->name[1] == 'h' && 
                entry->name[2] == 'e' && 
                entry->name[3] == 'l' && 
                entry->name[4] == 'l') {
                return true;
            }
        }
    }
    
    return false;
}

void kernel_setup(void) {
    // Initialize GDT
    load_gdt(&_gdt_gdtr);

    // Initialize interrupts
    pic_remap();
    initialize_idt();
    activate_keyboard_interrupt();
    
    // Clear screen
    framebuffer_clear();
    framebuffer_set_cursor(0, 0);

    // Initialize cursor position
    current_row = 0;
    current_col = 0;

    // Welcome message
    puts("========================================\n", 41, 0x0B);
    puts("     OS2025 Kernel Booting...     \n", 39, 0x0E);
    puts("========================================\n", 41, 0x0B);
    puts("\n", 1, 0x0F);

    // Initialize filesystem
    puts("[*] Initializing EXT2 filesystem...", 36, 0x07);
    initialize_filesystem_ext2();
    puts(" OK\n", 4, 0x0A);

    // Initialize paging
    puts("[*] Setting up paging...", 24, 0x07);
    gdt_install_tss();
    set_tss_register();
    paging_allocate_user_page_frame(&_paging_kernel_page_directory, (uint8_t*) 0);
    puts(" OK\n", 4, 0x0A);

    // Check if shell exists
    puts("[*] Checking for shell...", 25, 0x07);
    bool shell_exists = check_shell_exists();
    
    if (shell_exists) {
        puts(" FOUND\n", 7, 0x0A);
        puts("\n", 1, 0x0F);
        
        // Ask user what to do
        puts("Options:\n", 9, 0x0E);
        puts("  1. Load shell (press ENTER)\n", 30, 0x07);
        puts("  2. Test keyboard mode (press T)\n", 34, 0x07);
        puts("\nYour choice: ", 14, 0x0F);
        
        keyboard_state_activate();
        while (true) {
            char c;
            get_keyboard_buffer(&c);
            
            if (c == '\n') {
                // Load shell
                puts("\n\n[*] Loading shell into memory...", 33, 0x0E);
                
                struct EXT2DriverRequest request = {
                    .buf           = (uint8_t*) 0,
                    .name          = "shell",
                    .parent_inode  = 2,
                    .buffer_size   = 0x100000,
                    .name_len      = 5,
                };
                
                int8_t read_result = read(&request);
                
                if (read_result == 0) {
                    puts(" OK\n", 4, 0x0A);
                    puts("[*] Jumping to shell...\n\n", 25, 0x0E);
                    
                    // Small delay to see message
                    for (volatile int i = 0; i < 10000000; i++);
                    
                    // Jump to shell
                    set_tss_kernel_current_stack();
                    kernel_execute_user_program((void*) 0);
                } else {
                    puts(" FAILED\n", 8, 0x0C);
                    puts("Error code: ", 12, 0x0C);
                    putchar('0' + read_result, 0x0C);
                    puts("\n\nFalling back to test mode...\n", 31, 0x0E);
                    test_keyboard_mode();
                }
                break;
            } else if (c == 't' || c == 'T') {
                // Test mode
                puts("T\n\n", 3, 0x0F);
                test_keyboard_mode();
                break;
            }
        }
    } else {
        puts(" NOT FOUND\n", 11, 0x0C);
        puts("\n", 1, 0x0F);
        puts("Shell not found in filesystem!\n", 32, 0x0C);
        puts("Please run: make insert-shell\n\n", 32, 0x0E);
        puts("Starting keyboard test mode...\n", 32, 0x0B);
        test_keyboard_mode();
    }
    
    // If we reach here, something went wrong
    puts("\n\n[!] Kernel panic: Unexpected return from shell\n", 49, 0x4F);
    while(true);
}