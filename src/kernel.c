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
#include "header/process/process.h"
#include "header/scheduler/scheduler.h"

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

    /* 6) (BARU) Siapkan EXT2 request untuk shell */
    puts("[*] Creating initial process (shell)...\n", 40, 0x07);

    struct EXT2DriverRequest req = {
        .buf          = (uint8_t*)0x0,   // entrypoint user
        .name         = "shell",
        .name_len     = 5,
        .parent_inode = 2,               // root dir
        .buffer_size  = 0x100000         // 1 MiB
    };

    /* 7) Update TSS stack sebelum privilege change */
    set_tss_kernel_current_stack();

    /* 8) Create user process via process manager */
    int32_t rc = process_create_user_process(req);
    if (rc != PROCESS_CREATE_SUCCESS) {
        puts("    ERROR: Failed to create shell process\n", 44, 0x0C);
        while (1);
    }

    puts("    Shell process created successfully\n", 39, 0x0A);
    // puts("Before scheduler_init\n\n\n", 21, 0x0F); ini buat debug doang
    scheduler_init();
    scheduler_switch_to_next_process();
    // puts("After scheduler_init\n", 20, 0x0A); ini juga

    /* 9) Switch ke address space proses 0 */
    paging_use_page_directory(_process_list[0].context.page_directory_virtual_addr);

    __asm__ volatile("sti");
    puts("after sti\n", 20, 0x0A);
    keyboard_state_activate();

    puts("[*] Jumping to user-mode shell...\n", 36, 0x0E);

    /* 10) Lompat ke user mode, mulai eksekusi di 0x0 */
    kernel_execute_user_program((void*)0x0);


    /* Harusnya tidak pernah kembali ke sini */
    puts("ERROR: Returned from user mode!\n", 33, 0x0C);
    while (1);
}
