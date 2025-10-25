#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/stdlib/string.h"
#include "header/filesystem/ext2.h"
#include "header/driver/disk.h"

// Signature unik untuk file system kita
const uint8_t fs_signature[BLOCK_SIZE] = {
    'C', 'o', 'u', 'r', 's', 'e', ' ', 'D', 'e', 's', 'i', 'g', 'n', 'e', 'd', ' ',
    'b', 'y', ' ', 'L', 'a', 'b', ' ', 'S', 'i', 's', 't', 'e', 'r', ' ', 'I', 'T',
    'B', ' ', '2', '0', '2', '5', 
    [BLOCK_SIZE - 2] = 'O', 
    [BLOCK_SIZE - 1] = 'k'
};

static struct EXT2Superblock ext2_sb;
static struct EXT2BlockGroupDescriptorTable ext2_bgdt;


void create_ext2(void) {
    struct BlockBuffer blk;

    // Signature → block 0 (512 byte penuh)
    memset(&blk, 0, sizeof blk);
    memcpy(blk.buf, fs_signature, BLOCK_SIZE);
    write_blocks(&blk, BOOT_SECTOR, 1);

    // Merapikan block 1
    memset(&blk, 0, sizeof blk);
    write_blocks(&blk, 1, 1);

    // Superblock minimal → block 2
    memset(&ext2_sb, 0, sizeof ext2_sb);
    const uint32_t groups           = GROUPS_COUNT;
    const uint32_t blocks_per_group = BLOCKS_PER_GROUP;
    const uint32_t inodes_per_group = INODES_PER_GROUP;
    const uint32_t total_blocks     = blocks_per_group * groups;
    const uint32_t total_inodes     = inodes_per_group * groups;

    ext2_sb.s_inodes_count        = total_inodes;
    ext2_sb.s_blocks_count        = total_blocks;
    ext2_sb.s_r_blocks_count      = 0;

    ext2_sb.s_free_blocks_count   = total_blocks;
    ext2_sb.s_free_inodes_count   = total_inodes;

    // first_data_block menunjuk lokasi SB 
    ext2_sb.s_first_data_block    = 2;
    ext2_sb.s_first_ino           = 1;      // root index (dibuat di 2.6)

    ext2_sb.s_blocks_per_group    = blocks_per_group;
    ext2_sb.s_frags_per_group     = blocks_per_group;
    ext2_sb.s_inodes_per_group    = inodes_per_group;
    ext2_sb.s_magic               = EXT2_SUPER_MAGIC;
    ext2_sb.s_prealloc_blocks     = 0;
    ext2_sb.s_prealloc_dir_blocks = 0;

    memset(&blk, 0, sizeof blk);
    memcpy(blk.buf, &ext2_sb, sizeof ext2_sb);
    write_blocks(&blk, 2, 1);                                  // SB di block 2

    // 3) BGDT kosong → block 3
    memset(&ext2_bgdt, 0, sizeof ext2_bgdt);
    memset(&blk, 0, sizeof blk);
    memcpy(blk.buf, &ext2_bgdt, sizeof ext2_bgdt);
    write_blocks(&blk, 3, 1);                                  // BGDT di block 3
}


void initialize_filesystem_ext2(void) {
    if (is_empty_storage()) {
        create_ext2();
        return;
    }
    struct BlockBuffer blk = {0};

    read_blocks(&blk, 2, 1);                                   // load SB
    memcpy(&ext2_sb, blk.buf, sizeof ext2_sb);

    read_blocks(&blk, 3, 1);                                   // load BGDT
    memcpy(&ext2_bgdt, blk.buf, sizeof ext2_bgdt);
}

bool is_empty_storage(void) {
    struct BlockBuffer boot = {0};
    read_blocks(&boot, BOOT_SECTOR, 1);                 // BOOT_SECTOR = 0
    return memcmp(boot.buf, fs_signature, BLOCK_SIZE) != 0;
}

void sync_sb_bgdt(void) {
    struct BlockBuffer blk;

    memset(&blk, 0, sizeof blk);
    memcpy(blk.buf, &ext2_sb, sizeof ext2_sb);
    write_blocks(&blk, 2, 1);

    memset(&blk, 0, sizeof blk);
    memcpy(blk.buf, &ext2_bgdt, sizeof ext2_bgdt);
    write_blocks(&blk, 3, 1);
}

