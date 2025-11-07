#include "header/cpu/gdt.h"
#include "header/cpu/interrupt.h"

// Mendefinisikan GDT dengan 3 entri awal: Null, Kernel Code, Kernel Data
struct GlobalDescriptorTable global_descriptor_table = {
    .table = {
        // Null Descriptor
        {
            .segment_low = 0,
            .base_low = 0,
            .base_mid = 0,
            .type_bit = 0,
            .non_system = 0,
            .privilege = 0,
            .valid_bit = 0,
            .segment_high = 0,
            .avl = 0,
            .long_mode = 0,
            .opr_32_bit = 0,
            .granularity = 0,
            .base_high = 0,
        },
        // Kernel Code Descriptor
        {
            .segment_low = 0xFFFF,
            .base_low = 0,
            .base_mid = 0,
            .type_bit = 0xA, // 1010: Code, Executable, Readable
            .non_system = 1, // S-flag: Code or Data segment
            .privilege = 0,  // DPL: Ring 0 (Kernel)
            .valid_bit = 1,  // P-flag: Present
            .segment_high = 0xF,
            .avl = 0,
            .long_mode = 0,
            .opr_32_bit = 1,  // D/B-flag: 32-bit
            .granularity = 1, // G-flag: Limit in 4KB blocks
            .base_high = 0,
        },
        // Kernel Data Descriptor
        {
            .segment_low = 0xFFFF,
            .base_low = 0,
            .base_mid = 0,
            .type_bit = 0x2, // 0010: Data, Writable
            .non_system = 1, // S-flag: Code or Data segment
            .privilege = 0,  // DPL: Ring 0 (Kernel)
            .valid_bit = 1,  // P-flag: Present
            .segment_high = 0xF,
            .avl = 0,
            .long_mode = 0,
            .opr_32_bit = 1,  // D/B-flag: 32-bit
            .granularity = 1, // G-flag: Limit in 4KB blocks
            .base_high = 0,
        },
        // User Code Descriptor
        {
            .segment_low = 0xFFFF,
            .base_low = 0,
            .base_mid = 0,
            .type_bit = 0xA, // 1010: Code, Executable, Readable
            .non_system = 1, // S-flag: Code or Data segment
            .privilege = 3,  // DPL: Ring 3 (User)
            .valid_bit = 1,  // P-flag: Present
            .segment_high = 0xF,
            .avl = 0,
            .long_mode = 0,
            .opr_32_bit = 1,  // D/B-flag: 32-bit
            .granularity = 1, // G-flag: Limit in 4KB blocks
            .base_high = 0,
        },
        // User Data Descriptor
        {
            .segment_low = 0xFFFF,
            .base_low = 0,
            .base_mid = 0,
            .type_bit = 0x2, // 0010: Data, Writable
            .non_system = 1, // S-flag: Code or Data segment
            .privilege = 3,  // DPL: Ring 3 (User)
            .valid_bit = 1,  // P-flag: Present
            .segment_high = 0xF,
            .avl = 0,
            .long_mode = 0,
            .opr_32_bit = 1,  // D/B-flag: 32-bit
            .granularity = 1, // G-flag: Limit in 4KB blocks
            .base_high = 0,
        },
        {
            .segment_low = sizeof(struct TSSEntry),
            .base_low = 0,      // Base akan di-set oleh gdt_install_tss
            .base_mid = 0,
            .type_bit = 0x9,    // 1001: 32-bit TSS (Available)
            .non_system = 0,    // S-flag: System segment
            .privilege = 0,     // DPL: Ring 0 (Harus 0)
            .valid_bit = 1,     // P-flag: Present
            .segment_high = (sizeof(struct TSSEntry) & (0xF << 16)) >> 16,
            .avl = 0,
            .long_mode = 0,     // L bit
            .opr_32_bit = 1,    // D/B-flag: 1 (untuk 32-bit TSS)
            .granularity = 0,   // G-flag: Limit dalam bytes
            .base_high = 0,
        },
        {0}
    }
};

// Mendefinisikan GDTR untuk menunjuk ke GDT di atas

struct GDTR _gdt_gdtr = {
    .size = sizeof(global_descriptor_table) - 1,
    .address = &global_descriptor_table};

void gdt_install_tss(void)
{
    uint32_t base = (uint32_t)&_interrupt_tss_entry;
    global_descriptor_table.table[5].base_high = (base & (0xFF << 24)) >> 24;
    global_descriptor_table.table[5].base_mid = (base & (0xFF << 16)) >> 16;
    global_descriptor_table.table[5].base_low = base & 0xFFFF;
}
