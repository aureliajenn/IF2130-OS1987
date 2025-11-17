#ifndef _GDT_H
#define _GDT_H

#include <stdint.h>

// Some GDT Constant
#define GDT_MAX_ENTRY_COUNT 32
/**
 * As kernel SegmentDescriptor for code located at index 1 in GDT,
 * segment selector is sizeof(SegmentDescriptor) * 1 = 0x8
 */
#define GDT_KERNEL_CODE_SEGMENT_SELECTOR 0x8
#define GDT_KERNEL_DATA_SEGMENT_SELECTOR 0x10

#define GDT_USER_CODE_SEGMENT_SELECTOR 0x18
#define GDT_USER_DATA_SEGMENT_SELECTOR 0x20
#define GDT_TSS_SELECTOR               0x28

extern struct GDTR _gdt_gdtr;   

/**
 * Segment Descriptor storing system segment information.
 * Struct defined exactly as Intel Manual Segment Descriptor definition (Figure 3-8 Segment Descriptor).
 * Manual can be downloaded at www.intel.com/content/www/us/en/architecture-and-technology/64-ia-32-architectures-software-developer-vol-3a-part-1-manual.html/
 *
 * @param segment_low  16-bit lower-bit segment limit
 * @param base_low     16-bit lower-bit base address
 * @param base_mid     8-bit middle-bit base address
 * @param type_bit     4-bit contain type flags
 * @param non_system   1-bit contain system
 * @param privilege         DPL (Descriptor Privilege Level). 2 bits.
 * @param valid_bit         P-flag (Segment present). 1 bit.
 * @param segment_high      Bits 16-19 of segment limit
 * @param avl               Available for use by system software. 1 bit.
 * @param long_mode         L-flag (64-bit code segment). Should be 0 in 32-bit. 1 bit.
 * @param opr_32_bit        D/B-flag (Default operation size). 1 for 32-bit. 1 bit.
 * @param granularity       G-flag (Granularity). 1 for 4KB page granularity. 1 bit.
 * @param base_high         Bits 24-31 of base address
 */
struct SegmentDescriptor
{
    // First 32-bit
    uint16_t segment_low;
    uint16_t base_low;

    // Next 16-bit (Bit 32 to 47)
    uint8_t base_mid;
    uint8_t type_bit : 4;
    uint8_t non_system : 1;
    uint8_t privilege : 2;
    uint8_t valid_bit : 1;

    // Next 8-bit (Bit 48 to 55)
    uint8_t segment_high : 4;
    uint8_t avl : 1;
    uint8_t long_mode : 1; // Should be 0 in 32-bit protected mode
    uint8_t opr_32_bit : 1;
    uint8_t granularity : 1;

    // Last 8-bit (Bit 56 to 63)
    uint8_t base_high;

} __attribute__((packed));

/**
 * Global Descriptor Table containing list of segment descriptor. One GDT already defined in memory.c.
 * More details at https://wiki.osdev.org/GDT_Tutorial
 * @param table Fixed-width array of SegmentDescriptor with size GDT_MAX_ENTRY_COUNT
 */
struct GlobalDescriptorTable
{
    struct SegmentDescriptor table[GDT_MAX_ENTRY_COUNT];
} __attribute__((packed));

/**
 * GDTR, carrying information where's the GDT located and GDT size.
 * Global kernel variable defined at memory.c.
 *
 * @param size    Global Descriptor Table size, use sizeof operator
 * @param address GDT address, GDT should already defined properly
 */
struct GDTR
{
    uint16_t size;
    struct GlobalDescriptorTable *address;
} __attribute__((packed));

// Set GDT_TSS_SELECTOR with proper TSS values, accessing _interrupt_tss_entry
void gdt_install_tss(void);

#endif