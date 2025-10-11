#ifndef _IDT_H
#define _IDT_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

// IDT hard limit, see Intel x86 manual 3a - 6.10 Interrupt Descriptor Table
#define IDT_MAX_ENTRY_COUNT    256
#define ISR_STUB_TABLE_LIMIT   64
#define INTERRUPT_GATE_R_BIT_1 0b000
#define INTERRUPT_GATE_R_BIT_2 0b110
#define INTERRUPT_GATE_R_BIT_3 0b0

// Interrupt Handler / ISR stub for reducing code duplication, this array can be iterated in initialize_idt()
extern void *isr_stub_table[ISR_STUB_TABLE_LIMIT];

extern struct IDTR _idt_idtr;

/**
 * IDTGate, IDT entry that point into interrupt handler
 * Struct defined exactly in Intel x86 Vol 3a - Figure 6-2. IDT Gate Descriptors
 */
struct IDTGate {
    // First 32-bit (Bit 0 to 31)
    uint16_t offset_low;
    uint16_t segment;

    // Next 16-bit (Bit 32 to 47)
    uint8_t  _reserved   : 5;
    uint8_t  _r_bit_1    : 3; // Reserved
    uint8_t  _r_bit_2    : 3; // Reserved
    uint8_t  gate_32     : 1; // 1 for 32-bit gate
    uint8_t  _r_bit_3    : 1; // Reserved
    
    // Next 16-bit (Bit 48 to 63)
    uint8_t  privilege   : 2; // DPL
    uint8_t  valid_bit   : 1; // P-flag
    uint16_t offset_high : 13;
} __attribute__((packed));

/**
 * Interrupt Descriptor Table, containing lists of IDTGate.
 */
struct InterruptDescriptorTable {
    struct IDTGate table[IDT_MAX_ENTRY_COUNT];
} __attribute__((packed));

/**
 * IDTR, carrying information where's the IDT located and size.
 */
struct IDTR {
    uint16_t size;
    uint32_t address;
} __attribute__((packed));

/**
 * Set IDTGate with proper interrupt handler values.
 */
void set_interrupt_gate(uint8_t int_vector, void *handler_address, uint16_t gdt_seg_selector, uint8_t privilege);

/**
 * Set IDT with proper values and load with lidt
 */
void initialize_idt(void);

#endif