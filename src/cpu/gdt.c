#include "header/cpu/gdt.h"

// Mendefinisikan GDT dengan 3 entri awal: Null, Kernel Code, Kernel Data
struct GlobalDescriptorTable global_descriptor_table = {
    .table = {
        // Entry 0: Null Descriptor (wajib)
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
        // Entry 1: Kernel Code Segment (Ring 0)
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
        // Entry 2: Kernel Data Segment (Ring 0)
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
        }}};

// Mendefinisikan GDTR untuk menunjuk ke GDT di atas

struct GDTR _gdt_gdtr = {
    .size = sizeof(global_descriptor_table) - 1,
    .address = &global_descriptor_table};