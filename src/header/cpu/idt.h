#ifndef _IDT_H
#define _IDT_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define IDT_MAX_ENTRY_COUNT    256
#define ISR_STUB_TABLE_LIMIT   64
#define INTERRUPT_GATE_R_BIT_1 0b000
#define INTERRUPT_GATE_R_BIT_2 0b110
#define INTERRUPT_GATE_R_BIT_3 0b0


extern void *isr_stub_table[IDT_MAX_ENTRY_COUNT];
struct InterruptDescriptorTable;
extern struct InterruptDescriptorTable _idt;
struct IDTR {
    uint16_t size;
    uint32_t address;
} __attribute__((packed));

extern struct IDTR _idt_idtr;

/* Layout of a single IDT entry */
struct IDTGate {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t  zero;
    uint8_t  type_attr;
    uint16_t offset_high;
} __attribute__((packed));

struct InterruptDescriptorTable {
    struct IDTGate table[IDT_MAX_ENTRY_COUNT];
} __attribute__((packed));

void set_interrupt_gate(uint8_t vector, void *handler, uint16_t selector, uint8_t dpl);
void initialize_idt(void);

#endif

