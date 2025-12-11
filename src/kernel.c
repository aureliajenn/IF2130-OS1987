// src/kernel.c - FIXED VERSION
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
#include "header/cpu/portio.h"
#include "header/process/process.h"
#include "header/scheduler/scheduler.h"
#include "header/clock/clock.h"
#include "header/path/path.h"


void kernel_setup(void) {
    load_gdt(&_gdt_gdtr);
    pic_remap();
    initialize_idt();
    activate_keyboard_interrupt();
    framebuffer_clear();
    framebuffer_set_cursor(0, 0);
    initialize_filesystem_ext2();
    path_init();
    puts("[*] PATH initialized\n", 21, 0x0A);
    gdt_install_tss();
    set_tss_register();
    
    puts("BOOT - SINGLE PROCESS TEST\n", 27, 0x0F);
    puts("===========================\n", 28, 0x0B);
    
    puts("[*] Initializing clock...", 25, 0x07);
    clock_init();
    puts(" OK\n", 4, 0x0A);
    
    puts("[*] Creating shell process...", 29, 0x07);
    set_tss_kernel_current_stack();
    
    struct EXT2DriverRequest req = {
        .buf          = (uint8_t*)0x0,
        .name         = "shell",
        .name_len     = 5,
        .parent_inode = 2,
        .buffer_size  = 0x100000  // 1 MB - increased from 256KB!
    };
    
    int32_t result = process_create_user_process(req);
    if (result < 0) {
        puts(" FAIL (code: ", 13, 0x0C);
        // Print error code
        char c = '0' + result;
        puts(&c, 1, 0x0C);
        puts(")\n", 2, 0x0C);
        while (1);
    }
    puts(" OK\n", 4, 0x0A);
    
    puts("[*] Preparing scheduler...", 26, 0x07);
    scheduler_init();  // Use scheduler_init() instead of direct assignment
    puts(" OK\n", 4, 0x0A);
    
    puts("[*] Enabling interrupts...", 26, 0x07);
    __asm__ volatile("sti");
    puts(" OK\n", 4, 0x0A);
    
    puts("[*] Activating timer...", 23, 0x07);
    activate_timer_interrupt();
    puts(" OK\n", 4, 0x0A);
    
    puts("\n[*] Jumping to shell...\n", 25, 0x0E);
    scheduler_switch_to_next_process();
    
    while (1) __asm__("hlt");
}