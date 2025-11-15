#include "header/cpu/interrupt.h"
#include "header/cpu/portio.h"
#include "header/driver/keyboard.h"
#include "header/cpu/gdt.h"
#include "header/filesystem/ext2.h"
#include "header/driver/kernel_text.h" // Add this for puts and putchar
#include "header/text/framebuffer.h"

struct TSSEntry _interrupt_tss_entry = {
    .ss0 = GDT_KERNEL_DATA_SEGMENT_SELECTOR,
};

void io_wait(void)
{
    out(0x80, 0);
}

// Untuk mengirimkan Acknowledgement dari setiap IRQ (Interrupt Request)
void pic_ack(uint8_t irq)
{
    if (irq >= 8)
        out(PIC2_COMMAND, PIC_ACK);
    out(PIC1_COMMAND, PIC_ACK);
}

void pic_remap(void)
{
    // Starts the initialization sequence in cascade mode
    out(PIC1_COMMAND, ICW1_INIT | ICW1_ICW4);
    io_wait();
    out(PIC2_COMMAND, ICW1_INIT | ICW1_ICW4);
    io_wait();
    out(PIC1_DATA, PIC1_OFFSET); // ICW2: Master PIC vector offset
    io_wait();
    out(PIC2_DATA, PIC2_OFFSET); // ICW2: Slave PIC vector offset
    io_wait();
    out(PIC1_DATA, 0b0100); // ICW3: tell Master PIC, slave PIC at IRQ2 (0000 0100)
    io_wait();
    out(PIC2_DATA, 0b0010); // ICW3: tell Slave PIC its cascade identity (0000 0010)
    io_wait();

    out(PIC1_DATA, ICW4_8086);
    io_wait();
    out(PIC2_DATA, ICW4_8086);
    io_wait();

    // Disable all interrupts
    out(PIC1_DATA, PIC_DISABLE_ALL_MASK);
    out(PIC2_DATA, PIC_DISABLE_ALL_MASK);
}

void main_interrupt_handler(struct InterruptFrame frame)
{
    switch (frame.int_number)
    {
    case PIC1_OFFSET + IRQ_KEYBOARD:
        keyboard_isr();
        pic_ack(IRQ_KEYBOARD);
        break;

    default:
        // Buat menangani interrupt lain
        break;
    }
}

void activate_keyboard_interrupt(void)
{
    out(PIC1_DATA, in(PIC1_DATA) & ~(1 << IRQ_KEYBOARD));
}

void set_tss_kernel_current_stack(void)
{
    uint32_t stack_ptr;
    // Reading base stack frame instead esp
    __asm__ volatile("mov %%ebp, %0" : "=r"(stack_ptr) : /* <Empty> */);
    // Add 8 because 4 for ret address and other 4 is for stack_ptr variable
    _interrupt_tss_entry.esp0 = stack_ptr + 8;
}

void syscall_handler(struct InterruptFrame frame)
{
    switch (frame.cpu.general.eax)
    {
    case 0:
        // read syscall
        *((int8_t *)frame.cpu.general.ecx) = read((struct EXT2DriverRequest *)frame.cpu.general.ebx);
        break;

    case 1:
        // read_directory syscall
        *((int8_t *)frame.cpu.general.ecx) = read_directory((struct EXT2DriverRequest *)frame.cpu.general.ebx);
        break;

    case 2:
        // write syscall
        *((int8_t *)frame.cpu.general.ecx) = write((struct EXT2DriverRequest *)frame.cpu.general.ebx);
        break;

    case 3:
        // delete syscall
        *((int8_t *)frame.cpu.general.ecx) = delete(*(struct EXT2DriverRequest *)frame.cpu.general.ebx);
        break;

    case 4:
        // keyboard
        get_keyboard_buffer((char*)frame.cpu.general.ebx);
        break;

    case 5:
        // putchar syscall
        putchar((char)frame.cpu.general.ebx, (uint8_t)frame.cpu.general.ecx);
        break;

    case 6:
        // putchars syscall
        puts_len(
            (char*)frame.cpu.general.ebx,
            frame.cpu.general.ecx,
            frame.cpu.general.edx
        );
        break;

    case 7:
        // activate_keyboard syscall
        keyboard_state_activate();
        break;

    case 8:
        // deactivate_keyboard syscall
        keyboard_state_deactivate();
        break;

    case 9:
        // get_prompt syscall
        *((char*)frame.cpu.general.ebx) = get_end_of_buffer();
        *((uint32_t*)frame.cpu.general.ecx) = (uint32_t)get_kb_buf_len();
        {
            char temp = get_end_of_buffer();
            if (temp == '\n')
            {
                get_keyboard_buffer((char *)frame.cpu.general.edx);
                clear_keyboard_buffer();
            }
        }
        break;

    case 10:
        // clear framebuffer terminal
        framebuffer_clear();
        break;
    }
}