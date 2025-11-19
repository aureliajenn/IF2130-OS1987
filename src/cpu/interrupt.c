// src/cpu/interrupt.c
#include "header/cpu/interrupt.h"
#include "header/cpu/portio.h"
#include "header/driver/keyboard.h"
#include "header/cpu/gdt.h"
#include "header/filesystem/ext2.h"
#include "header/text/kernel_text.h"
#include "header/stdlib/string.h"
#include "header/kernel-entrypoint.h"
#include "header/text/framebuffer.h"
#include <stdint.h>

/* TSS instance (as in book) */
struct TSSEntry _interrupt_tss_entry = {
    .ss0 = GDT_KERNEL_DATA_SEGMENT_SELECTOR,
    .esp0 = 0
};

/* io_wait */
void io_wait(void) {
    out(0x80, 0);
}

/* PIC ack */
void pic_ack(uint8_t irq) {
    if (irq >= 8) {
        out(PIC2_COMMAND, PIC_ACK);
    }
    out(PIC1_COMMAND, PIC_ACK);
}

/* PIC remap - standard */
void pic_remap(void) {
    out(PIC1_COMMAND, ICW1_INIT | ICW1_ICW4);
    io_wait();
    out(PIC2_COMMAND, ICW1_INIT | ICW1_ICW4);
    io_wait();

    out(PIC1_DATA, PIC1_OFFSET);
    io_wait();
    out(PIC2_DATA, PIC2_OFFSET);
    io_wait();

    out(PIC1_DATA, 4); /* slave on IRQ2 */
    io_wait();
    out(PIC2_DATA, 2);
    io_wait();

    out(PIC1_DATA, ICW4_8086);
    io_wait();
    out(PIC2_DATA, ICW4_8086);
    io_wait();

    out(PIC1_DATA, PIC_DISABLE_ALL_MASK);
    out(PIC2_DATA, PIC_DISABLE_ALL_MASK);
}

/* activate keyboard IRQ (clear mask bit for IRQ_KEYBOARD on master PIC) */
void activate_keyboard_interrupt(void) {
    uint8_t mask = in(PIC1_DATA);
    mask &= ~(1 << IRQ_KEYBOARD);
    out(PIC1_DATA, mask);
}

/* Initialize TSS fields (esp0/ss0 and iomap) */
void initialize_tss(void) {
    // Clear semua field (opsional tapi recommended)
    memset(&_interrupt_tss_entry, 0, sizeof(struct TSSEntry));

    // TSS membutuhkan ss0 dan esp0 agar privilege change ke ring 0 valid
    _interrupt_tss_entry.ss0  = GDT_KERNEL_DATA_SEGMENT_SELECTOR;
    _interrupt_tss_entry.esp0 = (uint32_t)&_linker_kernel_stack_top;
}


/* Set TSS kernel ESP from current kernel stack (use ebp frame) */
void set_tss_kernel_current_stack(void) {
    uint32_t stack_ptr;
    __asm__ volatile ("mov %%ebp, %0" : "=r"(stack_ptr));
    _interrupt_tss_entry.esp0 = stack_ptr + 8;
}

char get_keyboard_char_blocking(void) {
    char c = 0;
    while (1) {
        get_keyboard_buffer(&c);
        if (c != 0) return c;
        io_wait(); /* small I/O pause to avoid busy burn */
    }
}

void syscall(struct InterruptFrame frame) {
    switch (frame.cpu.general.eax) {
        case 0: // read
            *((int8_t*) frame.cpu.general.ecx) = read(
                (struct EXT2DriverRequest*) frame.cpu.general.ebx
            );
            break;
        
        case 1: // read_directory
            *((int8_t*) frame.cpu.general.ecx) = read_directory(
                (struct EXT2DriverRequest*) frame.cpu.general.ebx
            );
            break;
        
        case 2: // write
            *((int8_t*) frame.cpu.general.ecx) = write(
                (struct EXT2DriverRequest*) frame.cpu.general.ebx
            );
            break;
        
        case 3: // delete
            {
            struct EXT2DriverRequest req;
            memcpy(&req, (void*)frame.cpu.general.ebx, sizeof(struct EXT2DriverRequest));
            int32_t ret = delete(req);
            if (frame.cpu.general.ecx)
                *((int32_t*)frame.cpu.general.ecx) = ret;
            break;
        }

        
        case 4: // get_keyboard_buffer
            get_keyboard_buffer((char*) frame.cpu.general.ebx);
            break;
        
        case 5: // putchar
            putchar(
                frame.cpu.general.ebx,  // char value
                frame.cpu.general.ecx   // color
            );
            break;
        
        case 6: // puts
            puts(
                (char*) frame.cpu.general.ebx, 
                frame.cpu.general.ecx, 
                frame.cpu.general.edx
            );
            break;
        
        case 7: // activate_keyboard
            keyboard_state_activate();
            activate_keyboard_interrupt();
            break;
        
        case 8: // move_text_cursor (NEW!)
            framebuffer_set_cursor(
                (uint8_t)frame.cpu.general.ebx,  // row
                (uint8_t)frame.cpu.general.ecx   // col
            );
            break;
        
        case 9: // clear_screen (NEW!)
            framebuffer_clear();
            framebuffer_set_cursor(0, 0);
            break;
    }
}

/* Main interrupt handler (book style: pass by value) */
void main_interrupt_handler(struct InterruptFrame frame) {
    uint32_t intno = frame.int_number;
    
    switch (intno) {
        case PIC1_OFFSET + IRQ_KEYBOARD:
            keyboard_isr();
            pic_ack(IRQ_KEYBOARD);
            break;
        
        case 0x30: /* syscall */
            syscall(frame);
            break;

        default:
            if (intno >= PIC1_OFFSET && intno < PIC1_OFFSET + 16) {
                uint8_t irq = intno - PIC1_OFFSET;
                pic_ack(irq);
            }
            break;
    }
}