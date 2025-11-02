#include <stdint.h>
#include <stdbool.h>
#include "header/cpu/gdt.h"
#include "header/kernel-entrypoint.h"
#include "header/text/framebuffer.h"
#include "header/driver/keyboard.h"
#include "header/cpu/interrupt.h"
#include "header/cpu/idt.h"
#include "header/driver/disk.h"
#include "header/filesystem/ext2.h"


void kernel_setup(void) {

    load_gdt(&_gdt_gdtr);

    //ini buat tes driver keyboard
    pic_remap();
    initialize_idt();
    activate_keyboard_interrupt();
    framebuffer_clear();
    framebuffer_set_cursor(0, 0);

    initialize_filesystem_ext2();

    struct EXT2DriverRequest test = {
        .buf = "Hello world",
        .name = "testFile",
        .name_len = 8,
        .parent_inode = 2,
        .is_directory = false,
        .buffer_size = 11
    };

    int8_t ret = write(&test);

    // Tampilkan return value ke layar QEMU
    // 'a' + 0 = 'a' (jika sukses)
    // 'a' + 1 = 'b' (jika file already exist)
    // 'a' + 2 = 'c' (jika parent invalid)
    framebuffer_write(0, 0, 'a' + ret, 0, 0xF);

    // framebuffer_write(0, 0, 'a' + ret, 0, 0xF);

    // for (uint32_t i = 0; i < 100000; i++) {
    //     if (if_dir_exist(i)) {
    //         framebuffer_write(1, 0, 'a' + if_dir_exist(i), 0, 0xF);
    //     }
    // }

    // framebuffer_write(2, 0, 'a' + is_empty_storage(), 0, 0xF);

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