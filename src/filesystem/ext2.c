#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/stdlib/string.h"
#include "header/filesystem/ext2.h"
#include "header/driver/disk.h"
#include "header/text/kernel_text.h"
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
// Static buffers (in BSS, not on stack)
static struct BlockBuffer _read_data_block;
static struct BlockBuffer _read_indirect_block;
static struct BlockBuffer _read_double_indirect;
static struct BlockBuffer _read_triple_indirect;


/* =================== HELPERS ============================*/
/* Helper: write directory entry into a block at offset */
// Debug function - add at top after includes
void inline_write_entry(
    struct BlockBuffer *blk,
    uint32_t off,
    struct EXT2DirectoryEntry *src,
    uint16_t rec_len
) {
    uint8_t *dst = (uint8_t*) blk->buf + off;

    /* Write inode (4 bytes) */
    dst[0] = (uint8_t)(src->inode & 0xFF);
    dst[1] = (uint8_t)((src->inode >> 8) & 0xFF);
    dst[2] = (uint8_t)((src->inode >> 16) & 0xFF);
    dst[3] = (uint8_t)((src->inode >> 24) & 0xFF);

    /* Write rec_len (2 bytes) */
    dst[4] = (uint8_t)(rec_len & 0xFF);
    dst[5] = (uint8_t)((rec_len >> 8) & 0xFF);

    /* Write name_len (1 byte) */
    dst[6] = src->name_len;
    
    /* Write file_type (1 byte) */
    dst[7] = src->file_type;

    /* Write name */
    for (uint32_t i = 0; i < src->name_len; i++)
        dst[8 + i] = src->name[i];
    
    /* Zero padding */
    for (uint32_t i = 8 + src->name_len; i < rec_len; i++)
        dst[i] = 0;
}

struct EXT2DirectoryEntry *get_directory_entry(void *ptr, uint32_t offset)
{
	uint8_t *byte_ptr = (uint8_t *)ptr;
	byte_ptr += offset;

	return (struct EXT2DirectoryEntry *)byte_ptr;
};

struct EXT2DirectoryEntry *get_next_directory_entry(struct EXT2DirectoryEntry *entry)
{
	uint8_t *byte_ptr = (uint8_t *)entry;
	byte_ptr += entry->rec_len;

	return (struct EXT2DirectoryEntry *)byte_ptr;
};

uint16_t get_entry_record_len(uint8_t name_len) {
    uint16_t sz = 8 + name_len;
    return (sz + 3) & ~3;
}

uint32_t get_dir_first_child_offset(void *ptr)
{
	uint8_t *byte_ptr = (uint8_t *)ptr;
	uint32_t offset = 0;

	bool fail = false;

	while (!fail)
	{
		struct EXT2DirectoryEntry *entry = (struct EXT2DirectoryEntry *)(byte_ptr + offset);
		if (entry->file_type == EXT2_FT_DIR)
		{
			return offset;
		}
		else if(entry->rec_len <= 0){
			fail = true;
		}
		offset += entry->rec_len;
	}
	return 0; 
}

uint32_t inode_to_bgd(uint32_t inode){
	return((inode-1)/INODES_PER_GROUP);
};

uint32_t inode_to_local(uint32_t inode){
	if((inode)%INODES_PER_GROUP == 0)return INODES_PER_GROUP;
	return((inode)%INODES_PER_GROUP);
};

struct EXT2Inode get_inode(uint32_t inode){
    uint32_t inode_bgd = inode_to_bgd(inode);
    uint32_t local_inode = inode_to_local(inode);
    uint32_t i_table_entry = (local_inode-1)/INODES_PER_TABLE;
    uint32_t i_t_inode_entry = (local_inode-1)%INODES_PER_TABLE;

    struct BlockBuffer inode_table;
    read_blocks(&inode_table, ext2_bgdt.table[inode_bgd].bg_inode_table + i_table_entry, 1);

    struct EXT2Inode* inode_table_ptr = (struct EXT2Inode*) &inode_table;
    inode_table_ptr += i_t_inode_entry;

    struct EXT2Inode ret_inode;
    memcpy(&ret_inode, inode_table_ptr, sizeof(struct EXT2Inode));
    
    return ret_inode;
}
void init_directory_table(struct EXT2Inode *node, uint32_t inode, uint32_t parent_inode) { 
    struct BlockBuffer bb;
    memset(&bb, 0x0, sizeof(bb));

    // Entry 0: "." (self reference)
    uint8_t *ptr = bb.buf;
    *(uint32_t*)(ptr + 0) = inode;
    *(uint16_t*)(ptr + 4) = 12;
    *(uint8_t*)(ptr + 6) = 1;
    *(uint8_t*)(ptr + 7) = EXT2_FT_DIR;
    ptr[8] = '.';
    // ptr[9-11] already zero from memset
    
    // Entry 1: ".." (parent reference)
    ptr = bb.buf + 12;  // Move to offset 12
    *(uint32_t*)(ptr + 0) = parent_inode;
    *(uint16_t*)(ptr + 4) = BLOCK_SIZE - 12;  // Remaining space
    *(uint8_t*)(ptr + 6) = 2;
    *(uint8_t*)(ptr + 7) = EXT2_FT_DIR;
    ptr[8] = '.';
    ptr[9] = '.';
    // ptr[10-11] already zero from memset
    
    // Write to disk
    write_blocks(&bb, node->i_block[0], 1);
    
    // Update inode metadata (but don't update filesystem counters here)
    node->i_blocks = 1;
    node->i_size = BLOCK_SIZE;
}
uint32_t find_entry_inode(struct EXT2DriverRequest* request, bool *is_valid_file){
    *is_valid_file = true;

    struct BlockBuffer dir_table_entry;
    struct EXT2Inode parent_dir = get_inode(request->parent_inode);

    for(int i = 0; i < 12; i++){
        if(parent_dir.i_block[i] == 0) continue;

        read_blocks(&dir_table_entry, parent_dir.i_block[i], 1);
        uint32_t byte_idx = 0;
        
        while(byte_idx < BLOCK_SIZE){
            struct EXT2DirectoryEntry* entry = (struct EXT2DirectoryEntry*)(dir_table_entry.buf + byte_idx);
            
            if (entry->rec_len == 0 || entry->rec_len > BLOCK_SIZE) break;
            
            if (entry->inode != 0 && 
                entry->name_len == request->name_len &&
                memcmp(request->name, entry->name, request->name_len) == 0) {
                
                *is_valid_file = (entry->file_type == EXT2_FT_REG_FILE || 
                                 entry->file_type == EXT2_FT_DIR);
                return entry->inode;
            }
            
            byte_idx += entry->rec_len;
        }
    }

    *is_valid_file = false;
    return 0;
}

uint8_t write_to_dir_table(uint32_t parent_inode, struct EXT2DirectoryEntry* fileEntry) {
    struct EXT2Inode parent_dir = get_inode(parent_inode);
    uint16_t needed = get_entry_record_len(fileEntry->name_len);
    struct BlockBuffer dir_block;

    for (int b = 0; b < 12; b++) {
        read_blocks(&dir_block, parent_dir.i_block[b], 1);
        uint32_t offset = 0;
        int entry_num = 0;

        while (offset < BLOCK_SIZE && entry_num < 20) {
            struct EXT2DirectoryEntry *entry =
                (struct EXT2DirectoryEntry *)(dir_block.buf + offset);

            uint16_t rec_len = entry->rec_len;
            
            // Validate rec_len
            if (rec_len < 8 || rec_len > BLOCK_SIZE - offset) {
                puts("  INVALID rec_len, breaking\n", 28, 0x0C);
                break;
            }

            /* CASE 1: UPDATE SAME NAME */
            if (entry->inode != 0 && entry->name_len == fileEntry->name_len) {
                uint8_t same = 1;
                for (uint8_t k = 0; k < entry->name_len; k++) {
                    if (entry->name[k] != fileEntry->name[k]) {
                        same = 0;
                        break;
                    }
                }

                if (same) {
                    puts("  CASE 1: Updating existing entry\n", 35, 0x0A);
                    struct EXT2DirectoryEntry tmp;
                    memset(&tmp, 0, sizeof(tmp));
                    tmp.inode = fileEntry->inode;
                    tmp.rec_len = rec_len;
                    tmp.name_len = fileEntry->name_len;
                    tmp.file_type = fileEntry->file_type;

                    for (uint8_t k = 0; k < tmp.name_len; k++)
                        tmp.name[k] = fileEntry->name[k];

                    inline_write_entry(&dir_block, offset, &tmp, rec_len);
                    write_blocks(&dir_block, parent_dir.i_block[b], 1);
                    return 0;
                }
            }

            /* CASE 2: EMPTY SLOT */
            if (entry->inode == 0 && rec_len >= needed) {
                puts("  CASE 2: Using empty slot\n", 27, 0x0A);
                struct EXT2DirectoryEntry tmp;
                memset(&tmp, 0, sizeof(tmp));
                tmp.inode = fileEntry->inode;
                tmp.rec_len = rec_len;
                tmp.name_len = fileEntry->name_len;
                tmp.file_type = fileEntry->file_type;

                for (uint8_t k = 0; k < tmp.name_len; k++)
                    tmp.name[k] = fileEntry->name[k];

                inline_write_entry(&dir_block, offset, &tmp, rec_len);
                write_blocks(&dir_block, parent_dir.i_block[b], 1);
                return 0;
            }

            /* CASE 3: SPLIT ENTRY */
            if (entry->inode != 0) {
                uint16_t actual = get_entry_record_len(entry->name_len);
                


                if (rec_len > actual) {
                    uint16_t free_space = rec_len - actual;


                    if (free_space >= needed) {
                        // puts("  CASE 3: Splitting entry\n", 26, 0x0A);
                        
                        // Update current entry's rec_len
                        uint8_t *p = (uint8_t*)dir_block.buf + offset + 4;
                        p[0] = (uint8_t)(actual & 0xFF);
                        p[1] = (uint8_t)((actual >> 8) & 0xFF);

                        struct EXT2DirectoryEntry newent;
                        memset(&newent, 0, sizeof(newent));
                        newent.inode = fileEntry->inode;
                        newent.rec_len = free_space;
                        newent.name_len = fileEntry->name_len;
                        newent.file_type = fileEntry->file_type;

                        for (uint8_t k = 0; k < newent.name_len; k++)
                            newent.name[k] = fileEntry->name[k];

                        inline_write_entry(&dir_block, offset + actual, &newent, free_space);
                        write_blocks(&dir_block, parent_dir.i_block[b], 1);
                        return 0;
                    }
                } else {
                }
            }

            offset += rec_len;
            entry_num++;
        }
    }

    puts("No space in direct blocks, return 1\n", 36, 0x0C);
    return 1;
}
uint32_t allocate_block(){
    for(uint32_t bgd = 0; bgd < GROUPS_COUNT; bgd++){
        struct BlockBuffer bitmap;
        read_blocks(&bitmap, ext2_bgdt.table[bgd].bg_block_bitmap, 1);
        
        uint32_t block_group_start = bgd*BLOCKS_PER_GROUP;
        
        for(uint32_t entry = 0; entry < BLOCKS_PER_GROUP/8; entry++){
            uint8_t bm_entry = bitmap.buf[entry];
            
            for(int bit = 0; bit < 8; bit++){
                if(((bm_entry >> bit) & 1) == 0){
                    uint32_t block_num = block_group_start + (8*entry) + bit;
                    
                    // Skip reserved blocks (0-3: boot, reserved, superblock, BGDT)
                    if (block_num < 4) {
                        continue;
                    }
                    // CRITICAL FIX: skip ALL metadata blocks INCLUDING root directory block
                    // metadata_end = 4 (boot+reserved+sb+bgdt) + 2 (bitmaps) + INODES_TABLE_BLOCK_COUNT + 1 (root dir)
                    uint32_t metadata_end = 4 + 2 + INODES_TABLE_BLOCK_COUNT + 1;
                    if (bgd == 0 && block_num < metadata_end) {
                        continue;
                    }
                    bm_entry |= (0x1 << bit);
                    bitmap.buf[entry] = bm_entry;
                    write_blocks(&bitmap, ext2_bgdt.table[bgd].bg_block_bitmap, 1);
                    ext2_bgdt.table[bgd].bg_free_blocks_count--;
                    ext2_sb.s_free_blocks_count--;
                    
                    return block_num;
                }
            }
        }
    }
    
    puts("allocate_block: NO FREE BLOCKS FOUND!\n", 38, 0x0C);
    return 0;
}
int8_t update_node_directory(struct EXT2Inode *node, uint32_t block_idx){
	
	struct BlockBuffer b_ptrs_of_indr;
	struct BlockBuffer indr_ptrs_of_d;
	struct BlockBuffer double_indr_ptrs_of_t;

	memset(&b_ptrs_of_indr,0x0,BLOCK_SIZE);
	memset(&indr_ptrs_of_d,0x0,BLOCK_SIZE);
	memset(&double_indr_ptrs_of_t,0x0,BLOCK_SIZE);

	for(int i = 0; i < 12; i++){

		if(node->i_block[i] == 0){
			node->i_block[i] = block_idx;
			node->i_size+=BLOCK_SIZE;
			return 0;
		}

	}

	if(node->i_block[12] == 0){
		 node->i_block[12] = allocate_block();
		 node->i_size+=BLOCK_SIZE;
	}
	else{
		read_blocks(&b_ptrs_of_indr,node->i_block[12],1);
	}

	uint32_t ptrs_direct[BLOCK_SIZE/sizeof(uint32_t)];
	memcpy(ptrs_direct, &b_ptrs_of_indr,sizeof(ptrs_direct));
	
	for(uint32_t i = 0; i < BLOCK_SIZE / sizeof(uint32_t); i++){

		if(ptrs_direct[i] == 0){
			ptrs_direct[i] = block_idx;
			node->i_size+=BLOCK_SIZE;
			write_blocks(ptrs_direct,node->i_block[12],1);
			return 0;
		}

		
	}

	memset(&b_ptrs_of_indr,0x0,BLOCK_SIZE);

	if(node->i_block[13] == 0){
		node->i_block[13] = allocate_block();
		node->i_size+=BLOCK_SIZE;
	}
	else{
		read_blocks(&indr_ptrs_of_d,node->i_block[13],1);
	}

	uint32_t ptrs_indr[BLOCK_SIZE/sizeof(uint32_t)];
	memcpy(ptrs_indr,&indr_ptrs_of_d,sizeof(ptrs_indr));
	
	for(uint32_t i = 0; i < BLOCK_SIZE / sizeof(uint32_t); i++){

		if(ptrs_indr[i] == 0){
			ptrs_indr[i] = allocate_block();
			node->i_size+=BLOCK_SIZE;
			write_blocks(ptrs_indr,node->i_block[13],1);

			struct BlockBuffer empty_indr;
			memset(&empty_indr,0x0,sizeof(empty_indr));
			write_blocks(&empty_indr,ptrs_indr[i],1);
		};

		read_blocks(&b_ptrs_of_indr,ptrs_indr[i],1);

		uint32_t ptrs_direct[BLOCK_SIZE/sizeof(uint32_t)];
		memcpy(ptrs_direct, &b_ptrs_of_indr,sizeof(ptrs_direct));
		
		for(uint32_t j = 0; j < BLOCK_SIZE / sizeof(uint32_t); j++){

			if(ptrs_direct[j] == 0){
				ptrs_direct[j] = block_idx;
				node->i_size+=BLOCK_SIZE;
				write_blocks(ptrs_direct,ptrs_indr[i],1);
				return 0;

			}
			
		}

	}

	memset(&b_ptrs_of_indr,0x0,BLOCK_SIZE);
	memset(&indr_ptrs_of_d,0x0,BLOCK_SIZE);

	if(node->i_block[14] == 0){
		node->i_block[14] = allocate_block();
		node->i_size+=BLOCK_SIZE;
	}
	else{
		read_blocks(&double_indr_ptrs_of_t,node->i_block[14],1);
	}

	uint32_t ptrs_double[BLOCK_SIZE/sizeof(uint32_t)];
	memcpy(ptrs_double,&double_indr_ptrs_of_t,sizeof(ptrs_double));

	for(uint32_t i = 0; i < BLOCK_SIZE/sizeof(uint32_t); i++){

		if(ptrs_double[i]==0){
			ptrs_double[i] = allocate_block();
			node->i_size+=BLOCK_SIZE;
			write_blocks(ptrs_double,node->i_block[14],1);

			struct BlockBuffer empty_double;
			memset(&empty_double,0x0,sizeof(empty_double));
			write_blocks(&empty_double,ptrs_double[i],1);

		};

		read_blocks(&indr_ptrs_of_d,ptrs_double[i],1);

		uint32_t ptrs_indr[BLOCK_SIZE/sizeof(uint32_t)];
		memcpy(ptrs_indr,&indr_ptrs_of_d,sizeof(ptrs_indr));
		
		for(uint32_t k = 0; k < BLOCK_SIZE / sizeof(uint32_t); k++){

			if(ptrs_indr[k] == 0){
				ptrs_indr[k] = allocate_block();
				node->i_size+=BLOCK_SIZE;
				write_blocks(ptrs_indr,ptrs_double[i],1);

				struct BlockBuffer empty_indr;
				memset(&empty_indr,0x0,sizeof(empty_indr));
				write_blocks(&empty_indr,ptrs_indr[i],1);
			}

			read_blocks(&b_ptrs_of_indr,ptrs_indr[k],1);

			uint32_t ptrs_direct[BLOCK_SIZE/sizeof(uint32_t)];
			memcpy(ptrs_direct, &b_ptrs_of_indr,sizeof(ptrs_direct));
			
			for(uint32_t j = 0; j < BLOCK_SIZE / sizeof(uint32_t); j++){

				if(ptrs_direct[j] == 0){
					ptrs_direct[j] = block_idx;
					node->i_size+=BLOCK_SIZE;
					write_blocks(ptrs_direct,ptrs_indr[k],1);
					return 0;
				}

				
			}

		}

	}

	return -1;

}

struct EXT2DirectoryEntry new_entry(uint32_t inode, uint8_t name_len, uint8_t file_type, char* name) {
    uint16_t rec_len = ((8 + name_len + 3) / 4) * 4;
    
    struct EXT2DirectoryEntry ret;
    memset(&ret, 0, rec_len);
    
    ret.inode = inode;
    ret.name_len = name_len;
    ret.file_type = file_type;
    ret.rec_len = rec_len;
    
    memcpy(ret.name, name, name_len);
    
    
    return ret;
};

uint8_t delete_dir_entry(uint32_t parent_inode, uint32_t entry_inode){
	struct BlockBuffer dir_table_entry;
	struct BlockBuffer b_ptrs_of_indr;
	struct BlockBuffer indr_ptrs_of_d;
	struct BlockBuffer double_indr_ptrs_of_t;

	memset(&dir_table_entry,0x0,BLOCK_SIZE);
	memset(&b_ptrs_of_indr,0x0,BLOCK_SIZE);
	memset(&indr_ptrs_of_d,0x0,BLOCK_SIZE);
	memset(&double_indr_ptrs_of_t,0x0,BLOCK_SIZE);

	struct EXT2Inode parent_dir = get_inode(parent_inode);

	for(int i = 0; i < 12; i++){

		if(parent_dir.i_block[i] == 0) continue;

		read_blocks(&dir_table_entry,parent_dir.i_block[i],1);
		
		uint32_t byte_idx = 0;
		struct EXT2DirectoryEntry* prev_entry = NULL;
		struct EXT2DirectoryEntry* entry = (struct EXT2DirectoryEntry*) &dir_table_entry; 
		
		while(byte_idx < BLOCK_SIZE){

			if (entry->rec_len == 0) break;

			entry = (struct EXT2DirectoryEntry*) (dir_table_entry.buf + byte_idx);
			
			if(entry->inode == entry_inode){
				
				if(prev_entry != NULL){
					prev_entry->rec_len += entry->rec_len;

				}

				entry->inode = 0;
				memset(entry->name,0x0,entry->name_len);
				entry->name_len = 0;
				write_blocks(&dir_table_entry,parent_dir.i_block[i],1);
			}

			prev_entry = entry;
			byte_idx+=entry->rec_len;
		}
	}

	memset(&dir_table_entry,0x0,BLOCK_SIZE);

	if(parent_dir.i_block[12]==0)return 1;
	read_blocks(&b_ptrs_of_indr,parent_dir.i_block[12],1);

	uint32_t ptrs_direct[BLOCK_SIZE/sizeof(uint32_t)];
	memcpy(ptrs_direct, &b_ptrs_of_indr,sizeof(ptrs_direct));
	
	for(uint32_t i = 0; i < BLOCK_SIZE / sizeof(uint32_t); i++){

		if(ptrs_direct[i] == 0) continue;

		read_blocks(&dir_table_entry,ptrs_direct[i],1);
		uint32_t byte_idx = 0;
		struct EXT2DirectoryEntry* prev_entry = NULL;
		struct EXT2DirectoryEntry* entry = (struct EXT2DirectoryEntry*) &dir_table_entry; 
		while(byte_idx < BLOCK_SIZE){

			if (entry->rec_len == 0) break;

			entry = (struct EXT2DirectoryEntry*) (dir_table_entry.buf + byte_idx);
			
			if(entry->inode == entry_inode){
				
				if(prev_entry != NULL){
					prev_entry->rec_len += entry->rec_len;

				}

				entry->inode = 0;
				memset(entry->name,0x0,entry->name_len);
				entry->name_len = 0;
				write_blocks(&dir_table_entry,parent_dir.i_block[i],1);
			}

			prev_entry = entry;
			byte_idx+=entry->rec_len;
		}
	}

	memset(&dir_table_entry,0x0,BLOCK_SIZE);
	memset(&b_ptrs_of_indr,0x0,BLOCK_SIZE);

	if(parent_dir.i_block[13]==0)return 1;
	read_blocks(&indr_ptrs_of_d,parent_dir.i_block[13],1);

	uint32_t ptrs_indr[BLOCK_SIZE/sizeof(uint32_t)];
	memcpy(ptrs_indr,&indr_ptrs_of_d,sizeof(ptrs_indr));
	
	for(uint32_t i = 0; i < BLOCK_SIZE / sizeof(uint32_t); i++){

		if(ptrs_indr[i] == 0) continue;

		read_blocks(&b_ptrs_of_indr,ptrs_indr[i],1);

		uint32_t ptrs_direct[BLOCK_SIZE/sizeof(uint32_t)];
		memcpy(ptrs_direct, &b_ptrs_of_indr,sizeof(ptrs_direct));
		
		for(uint32_t j = 0; j < BLOCK_SIZE / sizeof(uint32_t); j++){

			if(ptrs_direct[j] == 0) continue;

			read_blocks(&dir_table_entry,ptrs_direct[j],1);
			uint32_t byte_idx = 0;
			struct EXT2DirectoryEntry* prev_entry = NULL;
			struct EXT2DirectoryEntry* entry = (struct EXT2DirectoryEntry*) &dir_table_entry; 
			while(byte_idx < BLOCK_SIZE){

				if (entry->rec_len == 0) break;

				entry = (struct EXT2DirectoryEntry*) (dir_table_entry.buf + byte_idx);
				
				if(entry->inode == entry_inode){
					
					if(prev_entry != NULL){
						prev_entry->rec_len += entry->rec_len;

					}

					entry->inode = 0;
					memset(entry->name,0x0,entry->name_len);
					entry->name_len = 0;
					write_blocks(&dir_table_entry,parent_dir.i_block[i],1);
				}

				prev_entry = entry;

				byte_idx+=entry->rec_len;
			}
		}

	}

	memset(&dir_table_entry,0x0,BLOCK_SIZE);
	memset(&b_ptrs_of_indr,0x0,BLOCK_SIZE);
	memset(&indr_ptrs_of_d,0x0,BLOCK_SIZE);

	if(parent_dir.i_block[14]==0)return 1;
	read_blocks(&double_indr_ptrs_of_t,parent_dir.i_block[14],1);

	uint32_t ptrs_double[BLOCK_SIZE/sizeof(uint32_t)];
	memcpy(ptrs_double,&double_indr_ptrs_of_t,sizeof(ptrs_double));

	for(uint32_t i = 0; i < BLOCK_SIZE/sizeof(uint32_t); i++){

		if(ptrs_double[i]==0)continue;
		read_blocks(&indr_ptrs_of_d,ptrs_double[i],1);

		uint32_t ptrs_indr[BLOCK_SIZE/sizeof(uint32_t)];
		memcpy(ptrs_indr,&indr_ptrs_of_d,sizeof(ptrs_indr));
		
		for(uint32_t k = 0; k < BLOCK_SIZE / sizeof(uint32_t); k++){

			if(ptrs_indr[k] == 0) continue;

			read_blocks(&b_ptrs_of_indr,ptrs_indr[k],1);

			uint32_t ptrs_direct[BLOCK_SIZE/sizeof(uint32_t)];
			memcpy(ptrs_direct, &b_ptrs_of_indr,sizeof(ptrs_direct));
			
			for(uint32_t j = 0; j < BLOCK_SIZE / sizeof(uint32_t); j++){

				if(ptrs_direct[j] == 0) continue;

				read_blocks(&dir_table_entry,ptrs_direct[j],1);
				uint32_t byte_idx = 0;
				struct EXT2DirectoryEntry* entry = (struct EXT2DirectoryEntry*) &dir_table_entry; 
				while(byte_idx < BLOCK_SIZE){

					if (entry->rec_len == 0) break;

					struct EXT2DirectoryEntry* prev_entry = NULL;
					entry = (struct EXT2DirectoryEntry*) (dir_table_entry.buf + byte_idx);

					if(entry->inode == entry_inode){
						
						if(prev_entry != NULL){
							prev_entry->rec_len += entry->rec_len;

						}

						entry->inode = 0;
						memset(entry->name,0x0,entry->name_len);
						entry->name_len = 0;
						write_blocks(&dir_table_entry,parent_dir.i_block[i],1);
					}

					prev_entry = entry;

					byte_idx+=entry->rec_len;
				}
			}

		}

	}

	return 1;
}

/* =================== MAIN FUNCTION OF EXT32 FILESYSTEM ============================*/

void create_ext2(void) {
    struct BlockBuffer blk; 

    // 1. Write boot sector signature
    memset(&blk, 0, sizeof(blk));
    memcpy(blk.buf, fs_signature, BLOCK_SIZE);
    write_blocks(&blk, BOOT_SECTOR, 1);

    // 2. Clear block 1 (reserved)
    memset(&blk, 0, sizeof(blk));
    write_blocks(&blk, 1, 1);

    // 3. Initialize superblock
    memset(&ext2_sb, 0, sizeof(ext2_sb));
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
    ext2_sb.s_first_data_block    = 2;
    ext2_sb.s_first_ino           = 1;
    ext2_sb.s_blocks_per_group    = blocks_per_group;
    ext2_sb.s_frags_per_group     = blocks_per_group;
    ext2_sb.s_inodes_per_group    = inodes_per_group;
    ext2_sb.s_magic               = EXT2_SUPER_MAGIC;
    ext2_sb.s_prealloc_blocks     = 0;
    ext2_sb.s_prealloc_dir_blocks = 0;

    // 4. Initialize BGDT FIRST (sebelum allocate_block dipanggil!)
    memset(&ext2_bgdt, 0, sizeof(ext2_bgdt));
    uint32_t current_block = 4; 
    
    for (uint32_t i = 0; i < GROUPS_COUNT; i++) {
        ext2_bgdt.table[i].bg_block_bitmap = current_block++;
        ext2_bgdt.table[i].bg_inode_bitmap = current_block++;
        ext2_bgdt.table[i].bg_inode_table = current_block;
        current_block += INODES_TABLE_BLOCK_COUNT;
        ext2_bgdt.table[i].bg_free_blocks_count = BLOCKS_PER_GROUP;
        ext2_bgdt.table[i].bg_free_inodes_count = INODES_PER_GROUP;
        ext2_bgdt.table[i].bg_used_dirs_count = 0;
    }

    // 5. Clear bitmaps
    memset(&blk, 0, sizeof(blk));
    for (uint32_t i = 0; i < GROUPS_COUNT; i++) {
        write_blocks(&blk, ext2_bgdt.table[i].bg_block_bitmap, 1);
        write_blocks(&blk, ext2_bgdt.table[i].bg_inode_bitmap, 1);
    }

    // 5.5. RESERVE METADATA BLOCKS!
    // Mark blocks 0-3 as used (boot, reserved, superblock, BGDT)
    // Also mark block bitmap, inode bitmap, and inode table blocks
    struct BlockBuffer block_bitmap;
    read_blocks(&block_bitmap, ext2_bgdt.table[0].bg_block_bitmap, 1);
    
    // Reserve blocks 0-3
    block_bitmap.buf[0] |= 0x0F;  // bits 0,1,2,3
    
    // Calculate how many blocks are used for metadata in group 0
    uint32_t metadata_end = 4 + 2 + INODES_TABLE_BLOCK_COUNT;  
    // 4 = boot+reserved+sb+bgdt
    // 2 = block_bitmap + inode_bitmap
    // INODES_TABLE_BLOCK_COUNT = inode tables
    
    // Mark all metadata blocks as used
    for (uint32_t block = 0; block < metadata_end; block++) {
        uint32_t byte = block / 8;
        uint32_t bit = block % 8;
        block_bitmap.buf[byte] |= (1 << bit);
    }
    
    write_blocks(&block_bitmap, ext2_bgdt.table[0].bg_block_bitmap, 1);
    
    // Update free block count
    ext2_bgdt.table[0].bg_free_blocks_count = BLOCKS_PER_GROUP - metadata_end;
    ext2_sb.s_free_blocks_count = ext2_bgdt.table[0].bg_free_blocks_count;
    
    puts("Reserved metadata blocks: 0-", 28, 0x0A);
    if (metadata_end < 100) {
        if (metadata_end >= 10) putchar('0' + (metadata_end/10), 0x0A);
        putchar('0' + (metadata_end%10), 0x0A);
    }
    puts("\n", 1, 0x0A);

    // 6. Clear inode tables
    memset(&blk, 0, sizeof(blk));
    for (uint32_t i = 0; i < GROUPS_COUNT; i++) {
        for (uint32_t j = 0; j < INODES_TABLE_BLOCK_COUNT; j++) {
            write_blocks(&blk, ext2_bgdt.table[i].bg_inode_table + j, 1);
        }
    }

    // 7. Now allocate root block (BGDT sudah ready!)
    uint32_t root_block = allocate_block();
    if (root_block == 0) {
        puts("ERROR: Cannot allocate root block\n", 34, 0x0C);
        
        // Debug: print BGDT info
        puts("BGDT[0].bg_block_bitmap = ", 26, 0x0C);
        uint32_t bb = ext2_bgdt.table[0].bg_block_bitmap;
        putchar('0' + (bb/10), 0x0C);
        putchar('0' + (bb%10), 0x0C);
        puts("\n", 1, 0x0C);
        
        puts("BGDT[0].bg_free_blocks_count = ", 31, 0x0C);
        uint32_t fc = ext2_bgdt.table[0].bg_free_blocks_count;
        if (fc < 10000) {
            putchar('0' + (fc/1000), 0x0C);
            putchar('0' + ((fc/100)%10), 0x0C);
            putchar('0' + ((fc/10)%10), 0x0C);
            putchar('0' + (fc%10), 0x0C);
        }
        puts("\n", 1, 0x0C);
        
        return;
    }
    
    puts("Root block allocated at ", 24, 0x0A);
    if (root_block < 1000) {
        if (root_block >= 100) putchar('0' + (root_block/100), 0x0A);
        if (root_block >= 10) putchar('0' + ((root_block/10)%10), 0x0A);
        putchar('0' + (root_block%10), 0x0A);
    }
    puts("\n", 1, 0x0A);
    
    // 8. Mark inode 1 (reserved) and 2 (root) as used
    struct BlockBuffer inode_bitmap;
    read_blocks(&inode_bitmap, ext2_bgdt.table[0].bg_inode_bitmap, 1);
    inode_bitmap.buf[0] |= 0x06;  // Bits 1 and 2
    write_blocks(&inode_bitmap, ext2_bgdt.table[0].bg_inode_bitmap, 1);
    
    // 9. Create root inode
    uint32_t root_inode_num = 2;
    struct EXT2Inode root_inode_data;
    memset(&root_inode_data, 0, sizeof(root_inode_data));
    root_inode_data.i_mode = EXT2_S_IFDIR;
    root_inode_data.i_size = BLOCK_SIZE;
    root_inode_data.i_blocks = 1;
    root_inode_data.i_block[0] = root_block;
    
    // 10. Initialize directory table
    init_directory_table(&root_inode_data, root_inode_num, root_inode_num);
    
    // 11. Sync root inode to disk
    sync_node(&root_inode_data, root_inode_num);
    
    // 12. Update metadata counters
    ext2_sb.s_free_inodes_count -= 2;
    ext2_bgdt.table[0].bg_free_inodes_count -= 2;
    ext2_bgdt.table[0].bg_used_dirs_count = 1;

    // 13. Write superblock
    memset(&blk, 0, sizeof(blk));
    memcpy(blk.buf, &ext2_sb, sizeof(ext2_sb));
    write_blocks(&blk, 2, 1);

    // 14. Write BGDT
    memset(&blk, 0, sizeof(blk));
    memcpy(blk.buf, &ext2_bgdt, sizeof(ext2_bgdt));
    write_blocks(&blk, 3, 1);
    
    puts("Root directory created successfully\n", 37, 0x0A);
}

void initialize_filesystem_ext2(void) {
    if (is_empty_storage()) {
        create_ext2();
        return;
    } else {
    }
    struct BlockBuffer blk = {0};
    read_blocks(&blk, 2, 1);
    memcpy(&ext2_sb, blk.buf, sizeof ext2_sb);

    read_blocks(&blk, 3, 1);
    memcpy(&ext2_bgdt, blk.buf, sizeof ext2_bgdt);
}

bool is_empty_storage(void) {
    struct BlockBuffer boot = {0};
    read_blocks(&boot, BOOT_SECTOR, 1);
    
    // Use a much simpler signature check
    // Just check if the first few bytes look like valid filesystem data
    bool looks_like_fs = false;
    
    // Check if it has the EXT2 superblock magic at the expected location
    // Superblock is at block 1 (offset 1024), but let's check boot sector first
    if (boot.buf[0] != 0 || boot.buf[1] != 0) {
        // If first bytes aren't zero, it might have data
        looks_like_fs = true;
    }
    
    // Also check block 2 for EXT2 superblock magic
    struct BlockBuffer superblock;
    read_blocks(&superblock, 2, 1);
    struct EXT2Superblock *sb = (struct EXT2Superblock*)&superblock;
    
    if (sb->s_magic == EXT2_SUPER_MAGIC) {
        looks_like_fs = true;
    }
    
    bool is_empty = !looks_like_fs;
    
    return is_empty;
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



/* =============================== CRUD FUNC ======================================== */

/**
 * @brief EXT2 Folder / Directory read
 * @param request buf point to struct EXT2 Directory
 * @return Error code: 0 success - 1 not a folder - 2 not found - 3 parent folder invalid - -1 unknown
 */
int8_t read_directory(struct EXT2DriverRequest *request) {
    // Validate parent inode
    if(request->parent_inode <= 0 || request->parent_inode > INODES_PER_GROUP*GROUPS_COUNT){
        return 3;
    }

    // Check if parent is a directory
    if(!if_dir_exist(request->parent_inode)) {
        return 3;
    }

    struct EXT2Inode parent_metadata = get_inode(request->parent_inode);
    
    // Clear the buffer first
    memset(request->buf, 0, request->buffer_size);

    uint32_t buffer_size_remain = request->buffer_size;
    uint8_t* walker_ptr = (uint8_t*) request->buf;
    uint32_t total_bytes_copied = 0;

    struct BlockBuffer data_block;

    // Read direct blocks (0-11)
    for(int i = 0; i < 12; i++) {
        if(parent_metadata.i_block[i] == 0) {
            continue;
        }

        memset(&data_block, 0, sizeof(data_block));
        read_blocks(&data_block, parent_metadata.i_block[i], 1);
        
        // Validate block has valid directory entries
        uint32_t offset = 0;
        bool valid_block = false;
        
        while (offset < BLOCK_SIZE) {
            struct EXT2DirectoryEntry *entry = 
                (struct EXT2DirectoryEntry *)(data_block.buf + offset);
            
            // Check if this looks like a valid entry
            if (entry->rec_len < 8 || entry->rec_len > BLOCK_SIZE - offset) {
                break;
            }
            
            valid_block = true;
            offset += entry->rec_len;
        }
        
        if (!valid_block && i > 0) {
            // Skip invalid blocks (but allow first block to be empty)
            continue;
        }
        
        // Copy the entire block
        uint32_t bytes_to_copy = (buffer_size_remain < BLOCK_SIZE) ? 
                                  buffer_size_remain : BLOCK_SIZE;
        
        if(bytes_to_copy > 0) {
            memcpy(walker_ptr, data_block.buf, bytes_to_copy);
            walker_ptr += bytes_to_copy;
            buffer_size_remain -= bytes_to_copy;
            total_bytes_copied += bytes_to_copy;
        }

        if(buffer_size_remain == 0) {
            break;
        }
    }

    // TODO: Handle indirect blocks if needed
    
    return 0;
}
/**
 * @brief EXT2 read, read a file from file system
 * @param request All attribute will be used except is_dir for read, buffer_size will limit reading count
 * @return Error code: 0 success - 1 not a file - 2 not enough buffer - 3 not found - 4 parent folder invalid - -1 unknown
 */
int8_t read(struct EXT2DriverRequest *request){
    
    // if inode is not in range
    if(request->parent_inode <= 0 || request->parent_inode > INODES_PER_GROUP*GROUPS_COUNT){
        return 4;
    };

    // check if inode is a directory
    if(!if_dir_exist(request->parent_inode))return 4;

    bool is_valid_file = true;
    uint32_t inode_req = find_entry_inode(request, &is_valid_file);

    if(inode_req==0)return 3;

    struct EXT2Inode req_metadata = get_inode(inode_req);

    if(req_metadata.i_size > request->buffer_size) return 2;

    if((req_metadata.i_mode!=EXT2_S_IFDIR && req_metadata.i_mode!=EXT2_S_IFREG) || !is_valid_file) return 1;

    uint32_t buffer_size_remain = req_metadata.i_size;
    uint8_t* walker_ptr = (uint8_t*) request->buf;

    // Use static buffers instead of stack
    memset(&_read_data_block, 0x0, BLOCK_SIZE);
    memset(&_read_indirect_block, 0x0, BLOCK_SIZE);
    memset(&_read_double_indirect, 0x0, BLOCK_SIZE);
    memset(&_read_triple_indirect, 0x0, BLOCK_SIZE);

    // Direct blocks (0-11)
    for(int i = 0; i < 12; i++){
        if(req_metadata.i_block[i] == 0) continue;

        read_blocks(&_read_data_block, req_metadata.i_block[i], 1);
        
        if(buffer_size_remain > 0){
            if(buffer_size_remain / BLOCK_SIZE > 0){
                memcpy(walker_ptr, &_read_data_block, BLOCK_SIZE);
                walker_ptr += BLOCK_SIZE;
                buffer_size_remain -= BLOCK_SIZE;
            }
            else{
                memcpy(walker_ptr, &_read_data_block, buffer_size_remain);
                walker_ptr += buffer_size_remain;
                buffer_size_remain = 0;
            }
            if(buffer_size_remain == 0) return 0;
        }
    }

    // Single indirect block (12)
    memset(&_read_data_block, 0x0, BLOCK_SIZE);

    if(req_metadata.i_block[12] == 0) return 0;
    
    read_blocks(&_read_indirect_block, req_metadata.i_block[12], 1);

    uint32_t *ptrs_direct = (uint32_t *)_read_indirect_block.buf;
    
    for(uint32_t i = 0; i < BLOCK_SIZE / sizeof(uint32_t); i++){
        if(ptrs_direct[i] == 0) continue;

        read_blocks(&_read_data_block, ptrs_direct[i], 1);

        if(buffer_size_remain > 0){
            if(buffer_size_remain / BLOCK_SIZE > 0){
                memcpy(walker_ptr, &_read_data_block, BLOCK_SIZE);
                walker_ptr += BLOCK_SIZE;
                buffer_size_remain -= BLOCK_SIZE;
            }
            else{
                memcpy(walker_ptr, &_read_data_block, buffer_size_remain);
                walker_ptr += buffer_size_remain;
                buffer_size_remain = 0;
            }
            if(buffer_size_remain == 0) return 0;
        }
    }

    // Double indirect block (13)
    memset(&_read_data_block, 0x0, BLOCK_SIZE);
    memset(&_read_indirect_block, 0x0, BLOCK_SIZE);

    if(req_metadata.i_block[13] == 0) return 0;
    
    read_blocks(&_read_double_indirect, req_metadata.i_block[13], 1);

    uint32_t *ptrs_indr = (uint32_t *)_read_double_indirect.buf;
    
    for(uint32_t i = 0; i < BLOCK_SIZE / sizeof(uint32_t); i++){
        if(ptrs_indr[i] == 0) continue;

        read_blocks(&_read_indirect_block, ptrs_indr[i], 1);

        uint32_t *ptrs_direct2 = (uint32_t *)_read_indirect_block.buf;
        
        for(uint32_t j = 0; j < BLOCK_SIZE / sizeof(uint32_t); j++){
            if(ptrs_direct2[j] == 0) continue;

            read_blocks(&_read_data_block, ptrs_direct2[j], 1);

            if(buffer_size_remain > 0){
                if(buffer_size_remain / BLOCK_SIZE > 0){
                    memcpy(walker_ptr, &_read_data_block, BLOCK_SIZE);
                    walker_ptr += BLOCK_SIZE;
                    buffer_size_remain -= BLOCK_SIZE;
                }
                else{
                    memcpy(walker_ptr, &_read_data_block, buffer_size_remain);
                    walker_ptr += buffer_size_remain;
                    buffer_size_remain = 0;
                }
                if(buffer_size_remain == 0) return 0;
            }
        }
    }

    // Triple indirect block (14)
    memset(&_read_data_block, 0x0, BLOCK_SIZE);
    memset(&_read_indirect_block, 0x0, BLOCK_SIZE);
    memset(&_read_double_indirect, 0x0, BLOCK_SIZE);

    if(req_metadata.i_block[14] == 0) return 0;
    
    read_blocks(&_read_triple_indirect, req_metadata.i_block[14], 1);

    uint32_t *ptrs_double = (uint32_t *)_read_triple_indirect.buf;

    for(uint32_t i = 0; i < BLOCK_SIZE/sizeof(uint32_t); i++){
        if(ptrs_double[i] == 0) continue;

        read_blocks(&_read_double_indirect, ptrs_double[i], 1);

        uint32_t *ptrs_indr2 = (uint32_t *)_read_double_indirect.buf;
        
        for(uint32_t k = 0; k < BLOCK_SIZE / sizeof(uint32_t); k++){
            if(ptrs_indr2[k] == 0) continue;

            read_blocks(&_read_indirect_block, ptrs_indr2[k], 1);

            uint32_t *ptrs_direct3 = (uint32_t *)_read_indirect_block.buf;
            
            for(uint32_t j = 0; j < BLOCK_SIZE / sizeof(uint32_t); j++){
                if(ptrs_direct3[j] == 0) continue;

                read_blocks(&_read_data_block, ptrs_direct3[j], 1);

                if(buffer_size_remain / BLOCK_SIZE > 0){
                    memcpy(walker_ptr, &_read_data_block, BLOCK_SIZE);
                    walker_ptr += BLOCK_SIZE;
                    buffer_size_remain -= BLOCK_SIZE;
                }
                else{
                    memcpy(walker_ptr, &_read_data_block, buffer_size_remain);
                    walker_ptr += buffer_size_remain;
                    buffer_size_remain = 0;
                }
                if(buffer_size_remain == 0) return 0;
            }
        }
    }

    return 0;
};

int8_t write(struct EXT2DriverRequest *request){
       if (request->is_directory && request->name_len == 0) {

        // Read parent inode
        struct EXT2Inode parent_inode = get_inode(request->parent_inode);

        // Sanity check: must be directory
        if ((parent_inode.i_mode & EXT2_S_IFDIR) == 0) {
            return 1; // not directory
        }

        uint8_t *buf = (uint8_t *)request->buf;
        uint32_t total_blocks = request->buffer_size / BLOCK_SIZE;
        uint32_t written = 0;

        // Write direct blocks first
        for (int i = 0; i < 12 && written < total_blocks; i++) {
            if (parent_inode.i_block[i] == 0) {
                return 3;  // cannot extend directory in rename mode
            }
            struct BlockBuffer block;
            memcpy(block.buf, buf + written*BLOCK_SIZE, BLOCK_SIZE);
            write_blocks(&block, parent_inode.i_block[i], 1);
            written++;
        }

        // Single indirect block support
        if (written < total_blocks && parent_inode.i_block[12] != 0) {
            struct BlockBuffer indr;
            read_blocks(&indr, parent_inode.i_block[12], 1);
            uint32_t *ptrs = (uint32_t *)indr.buf;
            uint32_t per = BLOCK_SIZE / sizeof(uint32_t);

            for (uint32_t j = 0; j < per && written < total_blocks; j++) {
                if (ptrs[j] == 0) {
                    return 3; // cannot expand in rename-in-place
                }
                struct BlockBuffer block;
                memcpy(block.buf, buf + written*BLOCK_SIZE, BLOCK_SIZE);
                write_blocks(&block, ptrs[j], 1);
                written++;
            }
        }

        // All directory blocks written
        return 0;
    }
    // if inode is not in range
    if(request->parent_inode <= 0 || request->parent_inode > INODES_PER_GROUP*GROUPS_COUNT){
        return 2;
    }

    // check if parent inode is a directory
    if(!if_dir_exist(request->parent_inode)) {
        return 2;
    }

    // check if file exists already
    bool is_valid_file = true;
    uint32_t if_file_exists = find_entry_inode(request, &is_valid_file); 
    if(if_file_exists!=0) return 1;

    // Allocate new inode
    uint32_t inode_idx = allocate_node();
    if (inode_idx == 0) {
        return -1; // No free inodes
    }
    
    uint32_t bgd = inode_to_bgd(inode_idx);
 

    struct EXT2Inode inode;
    memset(&inode, 0x0, sizeof(inode));
    inode.i_mode = request->is_directory ? EXT2_S_IFDIR : EXT2_S_IFREG;
    inode.i_size = request->buffer_size;

    uint32_t max_free = 0;
    uint32_t prefered_bgd = bgd;

    for(uint32_t i = 0; i < GROUPS_COUNT; i++){
        if(max_free < ext2_bgdt.table[i].bg_free_blocks_count){
            max_free = ext2_bgdt.table[i].bg_free_blocks_count;
            prefered_bgd = i;
        }
    }

    if(request->is_directory){
        ext2_bgdt.table[bgd].bg_used_dirs_count += 1;
        inode.i_blocks = 1;
        inode.i_block[0] = allocate_block();
        if (inode.i_block[0] == 0) {
            // Failed to allocate block, rollback inode allocation
            return -1;
        }
        init_directory_table(&inode, inode_idx, request->parent_inode);
    }
    else{
        allocate_node_blocks(request->buf, &inode, prefered_bgd);
    }
    
    // Sync inode to disk
    sync_node(&inode, inode_idx);

    // Create directory entry
    struct EXT2DirectoryEntry req_entry;
    memset(&req_entry, 0x0, sizeof(struct EXT2DirectoryEntry));
    req_entry.inode = inode_idx;
    req_entry.name_len = request->name_len;
    req_entry.file_type = request->is_directory ? EXT2_FT_DIR : EXT2_FT_REG_FILE;
    
    // Copy name safely
    for (uint8_t i = 0; i < request->name_len; i++) {
        req_entry.name[i] = request->name[i];
    }
    
    // Calculate proper rec_len
    req_entry.rec_len = get_entry_record_len(request->name_len);

    // Write entry to parent directory
    uint8_t write_result = write_to_dir_table(request->parent_inode, &req_entry);

    if(write_result == 0){
        sync_sb_bgdt();
		// struct EXT2Inode parent = get_inode(request->parent_inode);
		// if (parent.i_block[0] != 0) {
		// 	debug_print_directory_block(parent.i_block[0]);
		// }
        return 0;
    }
    else if(write_result == 1){
        // Need new block for directory
        uint32_t new_block_idx = allocate_block();
        if (new_block_idx == 0) {
            return -1;
        }
        
        struct EXT2Inode parent_inode_entry = get_inode(request->parent_inode);
        if (update_node_directory(&parent_inode_entry, new_block_idx) == -1){
            return -1;
        } else {
            sync_node(&parent_inode_entry, request->parent_inode);
        }
        
        // Initialize new directory block
        struct BlockBuffer dir_entry;
        memset(&dir_entry, 0x0, BLOCK_SIZE);
        
        // The entry should span the entire block
        req_entry.rec_len = BLOCK_SIZE;
        
        // Write entry at beginning of block
        inline_write_entry(&dir_entry, 0, &req_entry, BLOCK_SIZE);
        write_blocks(&dir_entry, new_block_idx, 1);
        
        sync_sb_bgdt();
        return 0;
    }

    return -1;
}

int8_t delete(struct EXT2DriverRequest request){
	// if inode is not in range
	if(request.parent_inode <= 0 || request.parent_inode > INODES_PER_GROUP*GROUPS_COUNT){
		return 3;
	};

	// check if inode is a directory
	if(!if_dir_exist(request.parent_inode))return 3;

	bool is_valid_file = true;
	uint32_t inode_req = find_entry_inode(&request, &is_valid_file);

	if(inode_req==0)return 1;

	struct EXT2Inode req_metadata = get_inode(inode_req);

	if(request.is_directory){
		for(int i = 0; i < 15; i++){
			if(req_metadata.i_block[i]!=0){
                struct BlockBuffer bb;
                read_blocks(&bb, req_metadata.i_block[i], 1);

                uint32_t byte_idx = 0;
                
                while(byte_idx < BLOCK_SIZE){
                    struct EXT2DirectoryEntry* entry = (struct EXT2DirectoryEntry*)(bb.buf + byte_idx);
                    
                    if(entry->rec_len == 0) break;
                    if(entry->rec_len > BLOCK_SIZE) break; 
                    
                    if(entry->inode == 0) {
                        byte_idx += entry->rec_len;
                        continue;
                    }
                    
                    bool is_dot = (entry->name_len == 1 && entry->name[0] == '.');
                    bool is_dotdot = (entry->name_len == 2 && entry->name[0] == '.' && entry->name[1] == '.');
                    
                    if (!is_dot && !is_dotdot && entry->name_len > 0) {    
                        return 2; 
                        
                    }
                    
                    byte_idx += entry->rec_len;
                }
            }
        }
    }
	deallocate_node(inode_req);
	delete_dir_entry(request.parent_inode,inode_req);

	sync_sb_bgdt();

	return 0;	
}


/* =============================== MEMORY ======================================== */

void write_to_bitmap(struct BlockBuffer *bitmap, uint32_t local_block){
	uint8_t bitmap_byte = local_block/8;
	uint8_t data_byte = bitmap->buf[bitmap_byte];
	uint8_t bitmap_bit = (local_block%8);
	data_byte |= (0x1 << bitmap_bit);
	bitmap->buf[bitmap_byte] = data_byte;
};

uint32_t allocate_node(void){
    // Start from inode 3 (1=reserved, 2=root)
    static uint32_t next_inode = 3;
    
    struct BlockBuffer bb;
    for(uint32_t i = 0; i < GROUPS_COUNT; i++){
        uint32_t inode_block_id = ext2_bgdt.table[i].bg_inode_bitmap;
        read_blocks(&bb,inode_block_id,1);

        for(uint32_t j = 0; j < INODES_PER_GROUP/8; j++){
            uint8_t inode_byte = bb.buf[j];
            for(int k = 0; k < 8; k++){
                uint32_t potential_inode = (INODES_PER_GROUP*i) + (8*j) + k + 1;
                
                // Only allocate starting from inode 3
                if (potential_inode >= next_inode && ((inode_byte >> k) & 0x1) ==0){
                    inode_byte |= (0x1 << k);
                    bb.buf[j] = inode_byte;
                    write_blocks(&bb,ext2_bgdt.table[i].bg_inode_bitmap,1);
                    ext2_bgdt.table[i].bg_free_inodes_count--;
                    ext2_sb.s_free_inodes_count-=1;
                    next_inode = potential_inode + 1;
                    return potential_inode;
                }
            }
        }
    }
    return 0;
};

void allocate_node_blocks(void *ptr, struct EXT2Inode *node, uint32_t prefered_bgd){
	uint8_t* data_ptr = (uint8_t*)ptr;
	uint32_t n_blocks = (node->i_size + BLOCK_SIZE - 1) / BLOCK_SIZE;
	
	// misc variable
	uint32_t bs_over_32 = BLOCK_SIZE/sizeof(uint32_t); // it equates to 128 if block size is 512 bytes

	// load bitmap 
	struct BlockBuffer bitmap;
	read_blocks(&bitmap,ext2_bgdt.table[prefered_bgd].bg_block_bitmap,1);
	
	memset(node->i_block,0x0,sizeof(uint32_t)*15);
	
	// bitmap traversal
	uint32_t b_start = 0;
	uint32_t size_remain = node->i_size;
	uint32_t fit_len = 0;
	uint32_t group_start = prefered_bgd * BLOCKS_PER_GROUP;
	uint32_t abs_block = group_start;
	
	// CRITICAL FIX: Calculate metadata end for this group
	// For group 0: blocks 0-22 are reserved (boot, reserved, sb, bgdt, bitmaps, inode table, root dir)
	// metadata_end = 4 + 2 + INODES_TABLE_BLOCK_COUNT + 1 = 23 (so block 22 is protected)
	uint32_t metadata_end_in_group;
	if (prefered_bgd == 0) {
		metadata_end_in_group = 4 + 2 + INODES_TABLE_BLOCK_COUNT + 1;
	} else {
		metadata_end_in_group = 2 + INODES_TABLE_BLOCK_COUNT;
	}

	for (uint32_t i = 0; i < BLOCKS_PER_GROUP/8; i++) {
		
		uint8_t byte = bitmap.buf[i];
		
		for (int bit = 0; bit < 8; bit++) {
			
			uint32_t block_in_group = i*8 + bit;
			abs_block = group_start + block_in_group;
			
			// CRITICAL FIX: Skip metadata blocks including root directory!
			if (block_in_group < metadata_end_in_group) {
				b_start = 0;
				fit_len = 0;
				continue;
			}
			
			if (((byte >> bit) & 1) == 0) {
				if (b_start == 0) {
					b_start = abs_block;
					fit_len = 1;
				} 
				else {
					fit_len++;
				}
				if (fit_len >= n_blocks) {
					break;
				}
			}
			else {
				b_start = 0;
				fit_len = 0;
			}
		}
		if (fit_len >= n_blocks) {
			break;
		}
	}

	// allocate data blocks
	for(uint32_t i = 0; i < n_blocks; i++){
		struct BlockBuffer bb;
		memset(&bb,0x0,sizeof(bb));
		uint32_t curr_block = b_start+i;
		if(size_remain > sizeof(bb)){
			memcpy(&bb,data_ptr,sizeof(bb));
			data_ptr+=sizeof(bb);
			size_remain-=sizeof(bb);
		}
		else{
			memcpy(&bb,data_ptr,size_remain);
			size_remain -= size_remain;
		}
		write_blocks(&bb,curr_block,1);
		write_to_bitmap(&bitmap,(curr_block%BLOCKS_PER_GROUP));
	}

	// write bitmap after usage
	write_blocks(&bitmap,ext2_bgdt.table[prefered_bgd].bg_block_bitmap,1);
	
	// attributes to help block allocation
	uint32_t block_walker = b_start;
	uint32_t current_block = 0;
	
	// block pointer counters
	uint32_t direct_count = 0;
	uint32_t indirect_count = 0;
	uint32_t double_indr_count = 0;
	uint32_t triple_indr_count = 0;
	
	// assign inode direct pointer blocks
	for(current_block = 0; current_block < 12 && current_block < n_blocks; current_block++){
		node->i_block[current_block] = block_walker;
		block_walker++;
		direct_count++;
	}

	// assign inode indirect pointer blocks
	// the maximum is 128 blocks for the indirect block
	if(current_block < n_blocks){
		indirect_count+=1;
		node->i_block[12] = allocate_block();
		uint32_t indr_32[BLOCK_SIZE/sizeof(uint32_t)];
		memset(indr_32,0x0,sizeof(struct BlockBuffer));

		for(uint32_t i = 0; current_block < 12+bs_over_32 && current_block < n_blocks; i++){
			indr_32[i] = block_walker;
			block_walker++;
			current_block++;
			write_to_bitmap(&bitmap,(current_block%BLOCKS_PER_GROUP));
		}
		write_blocks(indr_32,node->i_block[12],1);
		
	} 

	// assign inode double indirect pointer blocks
	// the maximum is 128*128 blocks for the double indirect block
	if(current_block < n_blocks){

		// initialize double indirect block
		double_indr_count+=1;

		// allocate the double indirect block
		node->i_block[13] = allocate_block();
		uint32_t d_32[BLOCK_SIZE/sizeof(uint32_t)];
		memset(d_32,0x0,sizeof(struct BlockBuffer));

		for(uint32_t j = 0; j < bs_over_32 && current_block < n_blocks; j++){

			indirect_count+=1;

			// allocate local indirect pointer first
			uint32_t local_indr_block = allocate_block();

			uint32_t i_32[BLOCK_SIZE/sizeof(uint32_t)];
			memset(i_32,0x0,sizeof(struct BlockBuffer));

			for(uint32_t i = 0; i < bs_over_32 && current_block < n_blocks; i++){
				i_32[i] = block_walker;
				block_walker++;
				current_block++;
				write_to_bitmap(&bitmap,(current_block%BLOCKS_PER_GROUP));
			}

			write_blocks(i_32,local_indr_block,1);

			// insert a new entry to the doubly indirect
			d_32[j] = local_indr_block;

		};
		
		write_blocks(d_32,node->i_block[13],1);
		
	} 

	// implement triple indirect
	// the max is 128*128*128 blocks for triple indirect block
	if(current_block < n_blocks){

		// intialize triple indirect block
		triple_indr_count+=1;

		// allocate the triple indirect block
		node->i_block[14] = allocate_block();
		uint32_t t_32[BLOCK_SIZE/sizeof(uint32_t)];
		memset(t_32, 0x0, sizeof(struct BlockBuffer));

		for(uint32_t k = 0; k < bs_over_32 && current_block < n_blocks; k++){
			
			double_indr_count+=1;

			// allocate double indirect block
			uint32_t local_double_inode = allocate_block();

			// allocate the block buffer for double indirect
			uint32_t d_32[BLOCK_SIZE/sizeof(uint32_t)];
			memset(d_32,0x0,sizeof(struct BlockBuffer));

			for(uint32_t j = 0; j < bs_over_32 && current_block < n_blocks; j++){

				indirect_count+=1;

				// allocate local indirect pointer first
				uint32_t local_indr_block = allocate_block();

				uint32_t i_32[BLOCK_SIZE/sizeof(uint32_t)];
				memset(i_32,0x0,sizeof(struct BlockBuffer));

				for(uint32_t i = 0; i < bs_over_32 && current_block < n_blocks; i++){
					i_32[i] = block_walker;
					block_walker++;
					current_block++;
					write_to_bitmap(&bitmap,(current_block%BLOCKS_PER_GROUP));
				}

				write_blocks(i_32,local_indr_block,1);

				// insert a new entry to the doubly indirect
				d_32[j] = local_indr_block;

			}

			write_blocks(d_32,local_double_inode,1);

			// insert entry of double indirect into triple indireect
			t_32[k] = local_double_inode;

		};
		
		write_blocks(t_32,node->i_block[14],1);

	}

	// update the inode i->blocks information
	uint32_t total_blocks = n_blocks+indirect_count+double_indr_count+triple_indr_count; 
	node->i_blocks = total_blocks;

	ext2_sb.s_free_blocks_count-=total_blocks;
}

void sync_node(struct EXT2Inode *node, uint32_t inode){
	uint32_t bgd = inode_to_bgd(inode);
	uint32_t inode_table_block = ext2_bgdt.table[bgd].bg_inode_table;
	uint32_t local_inode = inode_to_local(inode);
	uint32_t local_table = (local_inode-1)/INODES_PER_TABLE;
	uint32_t entry_table = (local_inode-1)%INODES_PER_TABLE;	
	struct BlockBuffer bb;
	read_blocks(&bb,inode_table_block+local_table,1);
	struct EXT2Inode* inode_ptr = (struct EXT2Inode*)&bb; 
	inode_ptr+=entry_table;
	memcpy(inode_ptr, node, sizeof(struct EXT2Inode));
	write_blocks(&bb,inode_table_block+local_table,1);
	
}

bool if_dir_exist(uint32_t inode){

	if(inode > INODES_PER_GROUP*GROUPS_COUNT)return 0;

	uint32_t inode_bgd = inode_to_bgd(inode);
	uint32_t local_inode = inode_to_local(inode);
	uint32_t i_table_entry = (local_inode-1)/INODES_PER_TABLE;
	uint32_t i_t_inode_entry = (local_inode-1)%INODES_PER_TABLE;

	struct BlockBuffer inode_table;
	read_blocks(&inode_table,ext2_bgdt.table[inode_bgd].bg_inode_table+i_table_entry,1);
	
	struct EXT2Inode* inode_table_ptr = (struct EXT2Inode*) &inode_table;
	inode_table_ptr+=i_t_inode_entry;

	return (inode_table_ptr->i_mode == EXT2_S_IFDIR);

};


void mark_inode_free(struct BlockBuffer *bitmap, uint32_t local_inode){
	uint32_t idx  = local_inode - 1;
	uint32_t byte = idx / 8;
	uint8_t  bit  = idx % 8;
	uint8_t mask = ~(1u << bit);
	bitmap->buf[byte] &= mask;
}

void mark_block_free(struct BlockBuffer *bitmap, uint32_t local_block) {
	uint8_t bitmap_byte = local_block / 8;
	uint8_t bitmap_bit = local_block % 8;
	bitmap->buf[bitmap_byte] &= ~(1 << bitmap_bit);
}

void deallocate_blocks(void *loc, uint32_t blocks) {
	uint32_t *locations = (uint32_t*) loc;
	uint32_t last_bgd = 0;
	struct BlockBuffer bitmap;
	memset(&bitmap, 0x0, sizeof(bitmap));

	// Free direct blocks (first 12)
	for (uint32_t i = 0; i < 12 && i < blocks; i++) {
		deallocate_block(&locations[i], 1, &bitmap, 0, &last_bgd, false);
	}

	// Free single indirect (block 12)
	if (blocks > 12 && locations[12] != 0) {
		deallocate_block(&locations[12], 1, &bitmap, 1, &last_bgd, false);
	}

	// Free double indirect (block 13)
	if (blocks > 13 && locations[13] != 0) {
		deallocate_block(&locations[13], 1, &bitmap, 2, &last_bgd, false);
	}

	// Free triple indirect (block 14)
	if (blocks > 14 && locations[14] != 0) {
		deallocate_block(&locations[14], 1, &bitmap, 3, &last_bgd, false);
	}
}

uint32_t deallocate_block(uint32_t *locations, uint32_t blocks, struct BlockBuffer *bitmap, uint32_t depth, uint32_t *last_bgd, bool bgd_loaded){

	for(uint32_t i = 0; i < blocks; i++){

		if(locations[i] == 0) continue;

		uint32_t block_bgd = locations[i] / BLOCKS_PER_GROUP;
		uint32_t local_block = locations[i] % BLOCKS_PER_GROUP;
		
		if(block_bgd == 0 && local_block < 2)continue;
		
		if(*last_bgd!=block_bgd || !bgd_loaded){

			if(bgd_loaded)write_blocks(bitmap->buf,ext2_bgdt.table[*last_bgd].bg_block_bitmap,1);

			*last_bgd = block_bgd;
			read_blocks(bitmap->buf,ext2_bgdt.table[block_bgd].bg_block_bitmap,1);
			bgd_loaded = true;
		}

		mark_block_free(bitmap, local_block);
		write_blocks(bitmap->buf, ext2_bgdt.table[*last_bgd].bg_block_bitmap, 1);
		ext2_sb.s_free_blocks_count++;
		ext2_bgdt.table[*last_bgd].bg_free_blocks_count++;

		if(depth != 0){
			uint32_t direct_locations[BLOCK_SIZE/sizeof(uint32_t)];
			read_blocks(direct_locations,locations[i],1);
			*last_bgd = deallocate_block(direct_locations,BLOCK_SIZE/sizeof(uint32_t),bitmap,depth-1,last_bgd,false);
		}

		

	}

	if(bgd_loaded) {
		write_blocks(bitmap->buf, ext2_bgdt.table[*last_bgd].bg_block_bitmap, 1);
	}

	return *last_bgd;
};

void deallocate_node(uint32_t inode){
	struct EXT2Inode inode_entry;

	memset(&inode_entry,0x0,sizeof(struct EXT2Inode));
	
	inode_entry = get_inode(inode);

	ext2_sb.s_free_inodes_count+=1;

	// deallocate blocks
	deallocate_blocks(inode_entry.i_block,15);

	// inode bitmap rewrite
	struct BlockBuffer inode_bitmap;
	uint32_t bgd = inode_to_bgd(inode);
	read_blocks(&inode_bitmap,ext2_bgdt.table[bgd].bg_inode_bitmap,1);
	mark_inode_free(&inode_bitmap,inode_to_local(inode));
	write_blocks(&inode_bitmap,ext2_bgdt.table[bgd].bg_inode_bitmap,1);

	ext2_bgdt.table[bgd].bg_free_inodes_count++;

};