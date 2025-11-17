#include "header/cpu/idt.h"
#include <stdint.h>

/* REAL IDT INSTANCE — only one definition allowed */
struct InterruptDescriptorTable _idt __attribute__((aligned(0x10)));

/* IDTR structure */
struct IDTR _idt_idtr = {
    .size = sizeof(struct InterruptDescriptorTable) - 1,
    .address = (uint32_t)(uintptr_t)&_idt
};

void set_interrupt_gate(uint8_t int_vector, void *handler_address, uint16_t gdt_seg_selector, uint8_t dpl) {
    uint32_t addr = (uint32_t) handler_address;
    struct IDTGate *g = &_idt.table[int_vector];

    g->offset_low  = (uint16_t)(addr & 0xFFFF);
    g->selector    = gdt_seg_selector;
    g->zero        = 0;
    g->type_attr   = (1 << 7) | ((dpl & 0x3) << 5) | 0x0 | 0xE;
    g->offset_high = (uint16_t)((addr >> 16) & 0xFFFF);
}

void initialize_idt(void) {
    for (int i = 0; i < IDT_MAX_ENTRY_COUNT; i++) {
        _idt.table[i].offset_low  = 0;
        _idt.table[i].selector    = 0;
        _idt.table[i].zero        = 0;
        _idt.table[i].type_attr   = 0;
        _idt.table[i].offset_high = 0;
    }

    extern void *isr_stub_table[];

    for (int i = 0; i < IDT_MAX_ENTRY_COUNT; i++) {
        set_interrupt_gate(i, isr_stub_table[i], 0x08, 0);
    }

    /* syscall gate */
    set_interrupt_gate(0x30, isr_stub_table[0x30], 0x08, 3);

    __asm__ volatile("lidt %0" :: "m"(_idt_idtr));
}
