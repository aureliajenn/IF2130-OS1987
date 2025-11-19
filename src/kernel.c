// src/kernel.c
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

void kernel_setup(void) {
    /* 1) Basic kernel initialization */
    load_gdt(&_gdt_gdtr);
    initialize_tss();
    gdt_install_tss();
    set_tss_register();

    pic_remap();
    initialize_idt();
    activate_keyboard_interrupt();

    framebuffer_clear();
    framebuffer_set_cursor(0, 0);

    puts("BOOT\n", 5, 0x0F);
    puts("========================================\n", 41, 0x0B);
    puts("     OS2025 Booting...     \n", 28, 0x0E);
    puts("========================================\n", 41, 0x0B);
    puts("\n", 1, 0x0F);

    /* 2) Filesystem init */
    puts("[*] Initializing EXT2 filesystem...", 36, 0x07);
    initialize_filesystem_ext2();
    puts(" OK\n", 4, 0x0A);

    /* 3) Runtime diagnostics header */
    puts("[*] Performing runtime diagnostics...\n", 39, 0x07);

    /* 4) TSS check */
    bool tss_ok = (_interrupt_tss_entry.ss0 != 0 && _interrupt_tss_entry.esp0 != 0);
    puts("    TSS initialized (ss0/esp0): ", 32, 0x07);
    puts(tss_ok ? "OK\n" : "FAIL\n", tss_ok ? 3 : 5, tss_ok ? 0x0A : 0x0C);
    if (!tss_ok) {
        puts("    ERROR: TSS not properly initialized\n", 41, 0x0C);
        while (1);
    }

    /* 5) Check PDE[0] and PDE[768] presence */
    puts("    PDE[0] (identity) present: ", 31, 0x07);
    if (_paging_kernel_page_directory.table[0].flag.present_bit) {
        puts("OK\n", 3, 0x0A);
    } else {
        puts("FAIL\n", 5, 0x0C);
        while (1);
    }

    puts("    PDE[768] (higher-half) present: ", 36, 0x07);
    if (_paging_kernel_page_directory.table[0x300].flag.present_bit) {
        puts("OK\n", 3, 0x0A);
    } else {
        puts("FAIL\n", 5, 0x0C);
        while (1);
    }

    /* 6) Allocate user pages */
    puts("[*] Allocating user memory pages...\n", 37, 0x07);
    
    puts("    Allocating code page at 0x00000000...", 42, 0x07);
    if (!paging_allocate_user_page_frame(&_paging_kernel_page_directory, (void*)0x00000000)) {
        puts(" FAIL\n", 6, 0x0C);
        while (1);
    }
    puts(" OK\n", 4, 0x0A);

    puts("    Allocating stack page at 0x00400000...", 43, 0x07);
    if (!paging_allocate_user_page_frame(&_paging_kernel_page_directory, (void*)0x00400000)) {
        puts(" FAIL\n", 6, 0x0C);
        while (1);
    }
    puts(" OK\n", 4, 0x0A);

    /* 7) Read shell binary */
    puts("[*] Loading shell binary...\n", 29, 0x07);

    struct EXT2DriverRequest req = {
        .buf          = (uint8_t*)0x0,
        .name         = "shell",
        .name_len     = 5,
        .parent_inode = 2,
        .buffer_size  = 0x100000
    };

    int8_t status = read(&req);

    // FORCE re-enable interrupt setelah read
    __asm__ volatile("sti");  // ← TAMBAHKAN INI

    if (status != 0) {
        puts("    ERROR: Cannot read shell\n", 29, 0x0C);
        while (1);
    }
    puts("    Shell loaded at 0x00000000\n", 30, 0x0A);

    /* 8) Verify memory access */
    puts("[*] Verifying user memory access...\n", 37, 0x07);

    volatile uint8_t *user_code  = (uint8_t*)0x0;
    volatile uint8_t *user_stack = (uint8_t*)0x400000;

    uint8_t saved0 = user_code[0];
    uint8_t saved1 = user_code[1];
    uint8_t saved_stack = user_stack[0];

    puts("    Testing stack area write...", 31, 0x07);
    user_stack[0] = 0x90;
    if (user_stack[0] != 0x90) {
        puts(" FAIL\n", 6, 0x0C);
        while (1);
    }
    puts(" OK\n", 4, 0x0A);

    puts("    Testing code area write...", 30, 0x07);
    user_code[0] = 0x90;
    if (user_code[0] != 0x90) {
        puts(" FAIL\n", 6, 0x0C);
        while (1);
    }
    puts(" OK\n", 4, 0x0A);

    user_code[0] = saved0;
    user_code[1] = saved1;
    user_stack[0] = saved_stack;

    /* 9) TEST KEYBOARD IN KERNEL MODE */
    puts("\n[*] Testing keyboard in KERNEL mode...\n", 41, 0x0E);

    // Force enable interrupt
    __asm__ volatile("sti");
    activate_keyboard_interrupt();
    keyboard_state_activate();


    /* 10) Update TSS before privilege change */
    set_tss_kernel_current_stack();

    /* Small delay */
    for (volatile int i = 0; i < 1000000; i++);

    /* 11) Diagnostic summary */
    puts("\n========================================\n", 41, 0x0B);
    puts("Diagnostic Summary - TSS: OK - PDE[0]: OK\n", 43, 0x0A);
    puts("PDE[768]: OK - User frame: OK - Shell: OK\n", 43, 0x0A);
    puts("========================================\n", 41, 0x0B);
    puts("\n[*] Jumping to shell...\n\n", 26, 0x0E);

    /* 12) Jump to user mode */
    kernel_execute_user_program((void*)0x0);

    /* Should not return */
    puts("ERROR: Returned from user mode!\n", 33, 0x0C);
    while (1);
}