#include "header/cpu/idt.h"
#include "header/cpu/gdt.h" 
#include "header/cpu/interrupt.h"
#include <string.h> 

// Deklarasi tabel ISR dari file assembly (intsetup.s)
extern void* isr_stub_table[];

// Variabel global untuk tabel IDT dan pointernya (IDTR)
struct InterruptDescriptorTable idt;
struct IDTR idt_ptr;

void set_interrupt_gate(uint8_t int_vector, void* handler_address, uint16_t gdt_seg_selector, uint8_t privilege);


void initialize_idt(void) {
    /* 
     * TODO: 
     * Iterate all isr_stub_table,
     * Set all IDT entry with set_interrupt_gate()
     * with following values:
     * Vector: i
     * Handler Address: isr_stub_table[i]
     * Segment: GDT_KERNEL_CODE_SEGMENT_SELECTOR
     * Privilege: 0
     */
    
    memset(&idt, 0, sizeof(struct InterruptDescriptorTable));

    // Isi semua 256 entri IDT dengan handler dari assembly
    for (int i = 0; i < 256; i++) {
        set_interrupt_gate(i, isr_stub_table[i], GDT_KERNEL_CODE_SEGMENT_SELECTOR, 0);
    }

    // Siapkan pointer IDTR
    idt_ptr.size    = sizeof(struct InterruptDescriptorTable) - 1;
    idt_ptr.address = (uint32_t)&idt;

    //Load IDT ke register CPU
    __asm__ volatile("lidt %0" : : "m"(idt_ptr));

    //Mengaktifkan interrupt
    __asm__ volatile("sti");
}

void set_interrupt_gate(
    uint8_t  int_vector, 
    void     *handler_address, 
    uint16_t gdt_seg_selector, 
    uint8_t  privilege
) {
    struct IDTGate *idt_int_gate = &idt.table[int_vector];
    // TODO : Set handler offset, privilege & segment
    // Use &-bitmask, bitshift, and casting for offset 

    // Target system 32-bit and flag this as valid interrupt gate

    idt_int_gate->offset_low      = (uint32_t)handler_address & 0xFFFF;
    idt_int_gate->segment         = gdt_seg_selector;
    idt_int_gate->_reserved       = 0;
    idt_int_gate->_r_bit_1        = INTERRUPT_GATE_R_BIT_1;
    idt_int_gate->_r_bit_2        = INTERRUPT_GATE_R_BIT_2;
    idt_int_gate->gate_32         = 1; // Menandakan ini adalah 32-bit gate
    idt_int_gate->_r_bit_3        = INTERRUPT_GATE_R_BIT_3;
    idt_int_gate->privilege       = privilege;
    idt_int_gate->valid_bit       = 1; // P-flag (Present)
    idt_int_gate->offset_high     = ((uint32_t)handler_address >> 16) & 0x1FFF; // Ambil 13 bit teratas
}

