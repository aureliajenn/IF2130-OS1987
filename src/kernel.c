#include <stdint.h>
#include <stdbool.h>
#include "header/stdlib/string.h"
#include "header/cpu/gdt.h"
#include "header/kernel-entrypoint.h"
#include "header/text/framebuffer.h"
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

void kernel_setup(void) {

    load_gdt(&_gdt_gdtr);

    pic_remap();
    initialize_idt();
    activate_keyboard_interrupt();
    framebuffer_clear();

    // Initialize cursor position
    current_row = 0;
    current_col = 0;

    initialize_filesystem_ext2();
    //ini buat test write
    // char one_byte[] = "X";
    // struct EXT2DriverRequest req2 = {
    //     .buf = one_byte,
    //     .name = "tiny",
    //     .name_len = 4,
    //     .parent_inode = 2,
    //     .buffer_size = 1,
    //     .is_directory = 0
    // };
    
    // int8_t result2 = write(&req2);
    gdt_install_tss();
    set_tss_register();

    // Allocate first 4 MiB virtual memory
    paging_allocate_user_page_frame(&_paging_kernel_page_directory, (uint8_t*) 0);

    // Write shell into memory
    struct EXT2DriverRequest request = {
        .buf                   = (uint8_t*) 0,
        .name                  = "shell",
        .parent_inode          = 2,
        .buffer_size           = 0x100000,
        .name_len              = 5,
    };
    read(&request);


    // Set TSS $esp pointer and jump into shell 
    set_tss_kernel_current_stack();
    kernel_execute_user_program((void*) 0);

       
    while(true);

    // Di command dulu biar gak menimpa hasil create_ext2()
    // struct BlockBuffer b;
    // for (int i = 0; i < 512; i++) b.buf[i] = 'a' + i % 16;
    // write_blocks(&b, 5, 1);   
    // while (true);

    // INI UNTUK CH 1
    // int row = 0, col = 0;
    // keyboard_state_activate();
    // while (true) {
    //     char c;
    //     get_keyboard_buffer(&c);
    //     if (c) {
    //         framebuffer_write(row, col, c, 0xF, 0);
    //         if (col >= FRAMEBUFFER_WIDTH) {
    //             ++row;
    //             col = 0;
    //         } else {
    //             ++col;
    //         }
    //        framebuffer_set_cursor(row, col);
    //     }
    // }

    // ini buat tes doang (CH 1)
    /*
    framebuffer_clear();
    framebuffer_write(3, 8,  'H', 0, 0xF);
    framebuffer_write(3, 9,  'a', 0, 0xF);
    framebuffer_write(3, 10, 'i', 0, 0xF);
    framebuffer_write(3, 11, '!', 0, 0xF);
    framebuffer_set_cursor(3, 10);
    while (true);
    uint32_t a;
    uint32_t volatile b = 0x0000BABE;
    __asm__("mov $0xCAFE0000, %0" : "=r"(a));
    while (true) b += 1;*/
}