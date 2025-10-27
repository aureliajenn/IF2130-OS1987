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

/* =================== HELPERS ============================*/
struct EXT2DirectoryEntry *get_directory_entry(void *ptr, uint32_t offset)
{
	uint8_t *byte_ptr = (uint8_t *)ptr;
	byte_ptr += offset;

	return (struct EXT2DirectoryEntry *)byte_ptr;
};

struct EXT2DirectoryEntry *get_next_directory_entry(struct EXT2DirectoryEntry *entry)
{
	// jump to the next directory
	// rec_len to jump next directory
	uint8_t *byte_ptr = (uint8_t *)entry;
	byte_ptr += entry->rec_len;

	return (struct EXT2DirectoryEntry *)byte_ptr;
};

uint16_t get_entry_record_len(uint8_t name_len)
{
	uint16_t new_length = name_len + 8;
	if (name_len % 4 != 0)
	{
		uint16_t add = name_len - ((name_len / 4)*4);
		new_length += add;
	}
	return new_length;
};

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
	read_blocks(&inode_table,ext2_bgdt.table[inode_bgd].bg_inode_table+i_table_entry,1);

	struct EXT2Inode* inode_table_ptr = (struct EXT2Inode*) &inode_table;
	inode_table_ptr+=i_t_inode_entry;

	struct EXT2Inode ret_inode;
	memcpy(&ret_inode,inode_table_ptr,sizeof(struct EXT2Inode));
	return ret_inode;
}

void init_directory_table(struct EXT2Inode *node, uint32_t inode, uint32_t parent_inode){
	// directory entry addition to the parent's directory table is handled in CRUD
	// defining the directory table of the inode
	struct BlockBuffer bb;
	memset(&bb, 0x0, sizeof(bb));

	struct EXT2DirectoryEntry thisEntry={
		.inode = inode,
		.rec_len = 12,
		.name_len = 1,
		.file_type = (uint8_t)EXT2_FT_DIR,
		.name = "."
	}; // name of directory is "."

	struct EXT2DirectoryEntry parentEntry={
		.inode = parent_inode,
		.rec_len = BLOCK_SIZE-12,
		.name_len = 2,
		.file_type = (uint8_t)EXT2_FT_DIR,
		.name = ".."
	}; // name of directory is ".."

	// compress diretory entries into a list (directory table)
	memcpy(&bb,&thisEntry,thisEntry.rec_len);
	uint8_t* byte_ptr = (uint8_t*)&bb;
	byte_ptr+=thisEntry.rec_len;
	memcpy(byte_ptr,&parentEntry, parentEntry.name_len+8);
	write_blocks(&bb,node->i_block[0],1);

	ext2_sb.s_free_inodes_count-=1;
	ext2_bgdt.table[inode_to_bgd(inode)].bg_free_inodes_count-=1;
	ext2_bgdt.table[inode_to_bgd(inode)].bg_used_dirs_count+=2;
	node->i_blocks = 1;
	node->i_size = BLOCK_SIZE;
	
};

uint32_t find_entry_inode(struct EXT2DriverRequest* request, bool *is_valid_file){
	
	*is_valid_file = true;

	struct BlockBuffer dir_table_entry;
	struct BlockBuffer b_ptrs_of_indr;
	struct BlockBuffer indr_ptrs_of_d;
	struct BlockBuffer double_indr_ptrs_of_t;

	memset(&dir_table_entry,0x0,BLOCK_SIZE);
	memset(&b_ptrs_of_indr,0x0,BLOCK_SIZE);
	memset(&indr_ptrs_of_d,0x0,BLOCK_SIZE);
	memset(&double_indr_ptrs_of_t,0x0,BLOCK_SIZE);

	struct EXT2Inode parent_dir = get_inode(request->parent_inode);

	for(int i = 0; i < 12; i++){

		if(parent_dir.i_block[i] == 0) continue;

		read_blocks(&dir_table_entry,parent_dir.i_block[i],1);
		uint32_t byte_idx = 0;
		struct EXT2DirectoryEntry* entry = (struct EXT2DirectoryEntry*) &dir_table_entry; 
		while(byte_idx < BLOCK_SIZE){

			if (entry->rec_len == 0) break;

			entry = (struct EXT2DirectoryEntry*) (dir_table_entry.buf + byte_idx);
			int compare = memcmp(request->name,entry->name,request->name_len);
			if(((request->is_directory && entry->file_type == EXT2_FT_DIR)||
			(!request->is_directory && entry->file_type == EXT2_FT_REG_FILE))&&
			(entry->name_len == request->name_len) &&
			(compare==0)){
				return entry->inode;
			}
			else if(compare==0 && entry->file_type == EXT2_FT_UNKNOWN){
				*is_valid_file = EXT2_FT_UNKNOWN;
				return entry->inode;
			}
			byte_idx+=entry->rec_len;
		}
	}

	memset(&dir_table_entry,0x0,BLOCK_SIZE);

	// handle single indirect block
	if(parent_dir.i_block[12] == 0)return 0;
	read_blocks(&b_ptrs_of_indr,parent_dir.i_block[12],1);

	// cast to uint32_t
	uint32_t ptrs_direct[BLOCK_SIZE/sizeof(uint32_t)];
	memcpy(ptrs_direct, &b_ptrs_of_indr,sizeof(ptrs_direct));
	
	// iterate through every pointers of indirect
	for(uint32_t i = 0; i < BLOCK_SIZE / sizeof(uint32_t); i++){

		if(ptrs_direct[i] == 0) continue;

		read_blocks(&dir_table_entry,ptrs_direct[i],1);
		uint32_t byte_idx = 0;
		struct EXT2DirectoryEntry* entry = (struct EXT2DirectoryEntry*) &dir_table_entry; 
		while(byte_idx < BLOCK_SIZE){

			if (entry->rec_len == 0) break;

			entry = (struct EXT2DirectoryEntry*) (dir_table_entry.buf + byte_idx);
			int compare = memcmp(request->name,entry->name,request->name_len);
			if(((request->is_directory && entry->file_type == EXT2_FT_DIR)||
			(!request->is_directory && entry->file_type == EXT2_FT_REG_FILE))&&
			(entry->name_len == request->name_len) &&
			(compare==0)){
				return entry->inode;
			}
			else if(compare==0 && entry->file_type == EXT2_FT_UNKNOWN){
				*is_valid_file = EXT2_FT_UNKNOWN;
				return entry->inode;
			}
			byte_idx+=entry->rec_len;
		}
	}

	memset(&dir_table_entry,0x0,BLOCK_SIZE);
	memset(&b_ptrs_of_indr,0x0,BLOCK_SIZE);

	// handle double indirect block
	if(parent_dir.i_block[13] == 0)return 0;
	read_blocks(&indr_ptrs_of_d,parent_dir.i_block[13],1);

	// cast to uint32_t
	uint32_t ptrs_indr[BLOCK_SIZE/sizeof(uint32_t)];
	memcpy(ptrs_indr,&indr_ptrs_of_d,sizeof(ptrs_indr));
	
	// iterate through every indr of double
	for(uint32_t i = 0; i < BLOCK_SIZE / sizeof(uint32_t); i++){

		if(ptrs_indr[i] == 0) continue;

		// handle single indirect block
		read_blocks(&b_ptrs_of_indr,ptrs_indr[i],1);

		// cast to uint32_t
		uint32_t ptrs_direct[BLOCK_SIZE/sizeof(uint32_t)];
		memcpy(ptrs_direct, &b_ptrs_of_indr,sizeof(ptrs_direct));
		
		// iterate through every pointers of indirect
		for(uint32_t j = 0; j < BLOCK_SIZE / sizeof(uint32_t); j++){

			if(ptrs_direct[j] == 0) continue;

			read_blocks(&dir_table_entry,ptrs_direct[j],1);
			uint32_t byte_idx = 0;
			struct EXT2DirectoryEntry* entry = (struct EXT2DirectoryEntry*) &dir_table_entry; 
			while(byte_idx < BLOCK_SIZE){

				if (entry->rec_len == 0) break;

				entry = (struct EXT2DirectoryEntry*) (dir_table_entry.buf + byte_idx);
				int compare = memcmp(request->name,entry->name,request->name_len);
				if(((request->is_directory && entry->file_type == EXT2_FT_DIR)||
				(!request->is_directory && entry->file_type == EXT2_FT_REG_FILE))&&
				(entry->name_len == request->name_len) &&
				(compare==0)){
					return entry->inode;
				}
				else if(compare==0 && entry->file_type == EXT2_FT_UNKNOWN){
					*is_valid_file = EXT2_FT_UNKNOWN;
					return entry->inode;
				}
				byte_idx+=entry->rec_len;
			}
		}

	}

	memset(&dir_table_entry,0x0,BLOCK_SIZE);
	memset(&b_ptrs_of_indr,0x0,BLOCK_SIZE);
	memset(&indr_ptrs_of_d,0x0,BLOCK_SIZE);

	// handle triple indirect block
	if(parent_dir.i_block[14] == 0)return 0;
	read_blocks(&double_indr_ptrs_of_t,parent_dir.i_block[14],1);

	// cast to uint32_t
	uint32_t ptrs_double[BLOCK_SIZE/sizeof(uint32_t)];
	memcpy(ptrs_double,&double_indr_ptrs_of_t,sizeof(ptrs_double));

	// iterate through every double of triple
	for(uint32_t i = 0; i < BLOCK_SIZE/sizeof(uint32_t); i++){

		if(ptrs_double[i]==0){
            continue;
        };

		// handle double indirect block
		read_blocks(&indr_ptrs_of_d,ptrs_double[i],1);

		// cast to uint32_t
		uint32_t ptrs_indr[BLOCK_SIZE/sizeof(uint32_t)];
		memcpy(ptrs_indr,&indr_ptrs_of_d,sizeof(ptrs_indr));
		
		// iterate through every indr of double
		for(uint32_t k = 0; k < BLOCK_SIZE / sizeof(uint32_t); k++){

			if(ptrs_indr[k] == 0) continue;

			// handle single indirect block
			read_blocks(&b_ptrs_of_indr,ptrs_indr[k],1);

			// cast to uint32_t
			uint32_t ptrs_direct[BLOCK_SIZE/sizeof(uint32_t)];
			memcpy(ptrs_direct, &b_ptrs_of_indr,sizeof(ptrs_direct));
			
			// iterate through every pointers of indirect
			for(uint32_t j = 0; j < BLOCK_SIZE / sizeof(uint32_t); j++){

				if(ptrs_direct[j] == 0) continue;

				read_blocks(&dir_table_entry,ptrs_direct[j],1);
				uint32_t byte_idx = 0;
				struct EXT2DirectoryEntry* entry = (struct EXT2DirectoryEntry*) &dir_table_entry; 
				while(byte_idx < BLOCK_SIZE){

					if (entry->rec_len == 0) break;

					entry = (struct EXT2DirectoryEntry*) (dir_table_entry.buf + byte_idx);
					int compare = memcmp(request->name,entry->name,request->name_len);
					if(((request->is_directory && entry->file_type == EXT2_FT_DIR)||
					(!request->is_directory && entry->file_type == EXT2_FT_REG_FILE))&&
					(entry->name_len == request->name_len) &&
					(compare==0)){	
						return entry->inode;
					}
					else if(compare==0 && entry->file_type == EXT2_FT_UNKNOWN){
						*is_valid_file = EXT2_FT_UNKNOWN;
						return entry->inode;
					}
					byte_idx+=entry->rec_len;
				}
			}

		}

	}

	return 0;
};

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

/* =================== MAIN FUNCTION OF EXT32 FILESYSTEM ============================*/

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



/* =============================== CRUD FUNC ======================================== */

/**
 * @brief EXT2 Folder / Directory read
 * @param request buf point to struct EXT2 Directory
 * @return Error code: 0 success - 1 not a folder - 2 not found - 3 parent folder invalid - -1 unknown
 */
int8_t read_directory(struct EXT2DriverRequest *request){
    
	// if inode is not in range
	if(request->parent_inode <= 0 || request->parent_inode > INODES_PER_GROUP*GROUPS_COUNT){
		return 3;
	};

	// check if inode is a directory
	if(!if_dir_exist(request->parent_inode)){
        return 3;
    };

	bool is_valid_file = true;
	uint32_t inode_req = find_entry_inode(request, &is_valid_file);

	if(inode_req==0)return 2;

	struct EXT2Inode req_metadata = get_inode(inode_req);

	if(req_metadata.i_size > request->buffer_size) return -1;

	if(req_metadata.i_mode!=EXT2_S_IFDIR || !is_valid_file) return 1;

	uint32_t buffer_size_remain = request->buffer_size;
	uint8_t* walker_ptr = (uint8_t*) request->buf;

	struct BlockBuffer data_block;
	struct BlockBuffer b_ptrs_of_indr;
	struct BlockBuffer indr_ptrs_of_d;
	struct BlockBuffer double_indr_ptrs_of_t;

	memset(&data_block,0x0,BLOCK_SIZE);
	memset(&b_ptrs_of_indr,0x0,BLOCK_SIZE);
	memset(&indr_ptrs_of_d,0x0,BLOCK_SIZE);
	memset(&double_indr_ptrs_of_t,0x0,BLOCK_SIZE);

	for(int i = 0; i < 12; i++){

		if(req_metadata.i_block[i] == 0) continue;

		read_blocks(&data_block,req_metadata.i_block[i],1);
		
		if(buffer_size_remain > 0){
			if(buffer_size_remain / BLOCK_SIZE > 0){
				memcpy(walker_ptr,&data_block,BLOCK_SIZE);
				walker_ptr+=BLOCK_SIZE;
				buffer_size_remain-=BLOCK_SIZE;
			}
			else{
				memcpy(walker_ptr,&data_block,buffer_size_remain);
				walker_ptr+=buffer_size_remain;
				buffer_size_remain-=buffer_size_remain;
			}
			if(buffer_size_remain == 0) return 0;
		}

	}	

	memset(&data_block,0x0,BLOCK_SIZE);

	// handle single indirect block
	if(req_metadata.i_block[12] == 0)return 0;
	read_blocks(&b_ptrs_of_indr,req_metadata.i_block[12],1);

	// cast to uint32_t
	uint32_t ptrs_direct[BLOCK_SIZE/sizeof(uint32_t)];
	memcpy(ptrs_direct, &b_ptrs_of_indr,sizeof(ptrs_direct));
	
	// iterate through every pointers of indirect
	for(uint32_t i = 0; i < BLOCK_SIZE / sizeof(uint32_t); i++){

		if(ptrs_direct[i] == 0) continue;

		read_blocks(&data_block,ptrs_direct[i],1);

	}

	memset(&data_block,0x0,BLOCK_SIZE);
	memset(&b_ptrs_of_indr,0x0,BLOCK_SIZE);

	// handle double indirect block
	if(req_metadata.i_block[13] == 0)return 0;
	read_blocks(&indr_ptrs_of_d,req_metadata.i_block[13],1);

	// cast to uint32_t
	uint32_t ptrs_indr[BLOCK_SIZE/sizeof(uint32_t)];
	memcpy(ptrs_indr,&indr_ptrs_of_d,sizeof(ptrs_indr));
	
	// iterate through every indr of double
	for(uint32_t i = 0; i < BLOCK_SIZE / sizeof(uint32_t); i++){

		if(ptrs_indr[i] == 0) continue;

		// handle single indirect block
		read_blocks(&b_ptrs_of_indr,ptrs_indr[i],1);

		// cast to uint32_t
		uint32_t ptrs_direct[BLOCK_SIZE/sizeof(uint32_t)];
		memcpy(ptrs_direct, &b_ptrs_of_indr,sizeof(ptrs_direct));
		
		// iterate through every pointers of indirect
		for(uint32_t j = 0; j < BLOCK_SIZE / sizeof(uint32_t); j++){

			if(ptrs_direct[j] == 0) continue;

			read_blocks(&data_block,ptrs_direct[j],1);

			if(buffer_size_remain > 0){
				if(buffer_size_remain / BLOCK_SIZE > 0){
					memcpy(walker_ptr,&data_block,BLOCK_SIZE);
					walker_ptr+=BLOCK_SIZE;
					buffer_size_remain-=BLOCK_SIZE;
				}
				else{
					memcpy(walker_ptr,&data_block,buffer_size_remain);
					walker_ptr+=buffer_size_remain;
					buffer_size_remain-=buffer_size_remain;
				}
				if(buffer_size_remain == 0) return 0;
			}
			
		}

	}

	memset(&data_block,0x0,BLOCK_SIZE);
	memset(&b_ptrs_of_indr,0x0,BLOCK_SIZE);
	memset(&indr_ptrs_of_d,0x0,BLOCK_SIZE);

	// handle triple indirect block
	if(req_metadata.i_block[14] == 0)return 0;
	read_blocks(&double_indr_ptrs_of_t,req_metadata.i_block[14],1);

	// cast to uint32_t
	uint32_t ptrs_double[BLOCK_SIZE/sizeof(uint32_t)];
	memcpy(ptrs_double,&double_indr_ptrs_of_t,sizeof(ptrs_double));

	// iterate through every double of triple
	for(uint32_t i = 0; i < BLOCK_SIZE/sizeof(uint32_t); i++){

		if(ptrs_double[i]==0)continue;

		// handle double indirect block
		read_blocks(&indr_ptrs_of_d,ptrs_double[i],1);

		// cast to uint32_t
		uint32_t ptrs_indr[BLOCK_SIZE/sizeof(uint32_t)];
		memcpy(ptrs_indr,&indr_ptrs_of_d,sizeof(ptrs_indr));
		
		// iterate through every indr of double
		for(uint32_t k = 0; k < BLOCK_SIZE / sizeof(uint32_t); k++){

			if(ptrs_indr[k] == 0) continue;

			// handle single indirect block
			read_blocks(&b_ptrs_of_indr,ptrs_indr[k],1);

			// cast to uint32_t
			uint32_t ptrs_direct[BLOCK_SIZE/sizeof(uint32_t)];
			memcpy(ptrs_direct, &b_ptrs_of_indr,sizeof(ptrs_direct));
			
			// iterate through every pointers of indirect
			for(uint32_t j = 0; j < BLOCK_SIZE / sizeof(uint32_t); j++){

				if(ptrs_direct[j] == 0) continue;

				read_blocks(&data_block,ptrs_direct[j],1);

				if(buffer_size_remain / BLOCK_SIZE > 0){
					memcpy(walker_ptr,&data_block,BLOCK_SIZE);
					walker_ptr+=BLOCK_SIZE;
					buffer_size_remain-=BLOCK_SIZE;
				}
				else{
					memcpy(walker_ptr,&data_block,buffer_size_remain);
					walker_ptr+=buffer_size_remain;
					buffer_size_remain-=buffer_size_remain;
				}
				if(buffer_size_remain == 0) return 0;
				
			}

		}

	}
	return 0;
};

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

	struct BlockBuffer data_block;
	struct BlockBuffer b_ptrs_of_indr;
	struct BlockBuffer indr_ptrs_of_d;
	struct BlockBuffer double_indr_ptrs_of_t;

	memset(&data_block,0x0,BLOCK_SIZE);
	memset(&b_ptrs_of_indr,0x0,BLOCK_SIZE);
	memset(&indr_ptrs_of_d,0x0,BLOCK_SIZE);
	memset(&double_indr_ptrs_of_t,0x0,BLOCK_SIZE);

	for(int i = 0; i < 12; i++){

		if(req_metadata.i_block[i] == 0) continue;

		read_blocks(&data_block,req_metadata.i_block[i],1);
		
		if(buffer_size_remain > 0){
			if(buffer_size_remain / BLOCK_SIZE > 0){
				memcpy(walker_ptr,&data_block,BLOCK_SIZE);
				walker_ptr+=BLOCK_SIZE;
				buffer_size_remain-=BLOCK_SIZE;
			}
			else{
				memcpy(walker_ptr,&data_block,buffer_size_remain);
				walker_ptr+=buffer_size_remain;
				buffer_size_remain-=buffer_size_remain;
			}
			if(buffer_size_remain == 0) return 0;
		}

	}	

	memset(&data_block,0x0,BLOCK_SIZE);

	// handle single indirect block
	if(req_metadata.i_block[12] == 0)return 0;
	read_blocks(&b_ptrs_of_indr,req_metadata.i_block[12],1);

	// cast to uint32_t
	uint32_t ptrs_direct[BLOCK_SIZE/sizeof(uint32_t)];
	memcpy(ptrs_direct, &b_ptrs_of_indr,sizeof(ptrs_direct));
	
	// iterate through every pointers of indirect
	for(uint32_t i = 0; i < BLOCK_SIZE / sizeof(uint32_t); i++){

		if(ptrs_direct[i] == 0) continue;

		read_blocks(&data_block,ptrs_direct[i],1);

		if(buffer_size_remain > 0){
			if(buffer_size_remain / BLOCK_SIZE > 0){
				memcpy(walker_ptr,&data_block,BLOCK_SIZE);
				walker_ptr+=BLOCK_SIZE;
				buffer_size_remain-=BLOCK_SIZE;
			}
			else{
				memcpy(walker_ptr,&data_block,buffer_size_remain);
				walker_ptr+=buffer_size_remain;
				buffer_size_remain-=buffer_size_remain;
			}
			if(buffer_size_remain == 0) return 0;
		}

	}

	memset(&data_block,0x0,BLOCK_SIZE);
	memset(&b_ptrs_of_indr,0x0,BLOCK_SIZE);

	// handle double indirect block
	if(req_metadata.i_block[13] == 0)return 0;
	read_blocks(&indr_ptrs_of_d,req_metadata.i_block[13],1);

	// cast to uint32_t
	uint32_t ptrs_indr[BLOCK_SIZE/sizeof(uint32_t)];
	memcpy(ptrs_indr,&indr_ptrs_of_d,sizeof(ptrs_indr));
	
	// iterate through every indr of double
	for(uint32_t i = 0; i < BLOCK_SIZE / sizeof(uint32_t); i++){

		if(ptrs_indr[i] == 0) continue;

		// handle single indirect block
		read_blocks(&b_ptrs_of_indr,ptrs_indr[i],1);

		// cast to uint32_t
		uint32_t ptrs_direct[BLOCK_SIZE/sizeof(uint32_t)];
		memcpy(ptrs_direct, &b_ptrs_of_indr,sizeof(ptrs_direct));
		
		// iterate through every pointers of indirect
		for(uint32_t j = 0; j < BLOCK_SIZE / sizeof(uint32_t); j++){

			if(ptrs_direct[j] == 0) continue;

			read_blocks(&data_block,ptrs_direct[j],1);

			if(buffer_size_remain > 0){
				if(buffer_size_remain / BLOCK_SIZE > 0){
					memcpy(walker_ptr,&data_block,BLOCK_SIZE);
					walker_ptr+=BLOCK_SIZE;
					buffer_size_remain-=BLOCK_SIZE;
				}
				else{
					memcpy(walker_ptr,&data_block,buffer_size_remain);
					walker_ptr+=buffer_size_remain;
					buffer_size_remain-=buffer_size_remain;
				}
				if(buffer_size_remain == 0) return 0;
			}
			
		}

	}

	memset(&data_block,0x0,BLOCK_SIZE);
	memset(&b_ptrs_of_indr,0x0,BLOCK_SIZE);
	memset(&indr_ptrs_of_d,0x0,BLOCK_SIZE);

	// handle triple indirect block
	if(req_metadata.i_block[14] == 0)return 0;
	read_blocks(&double_indr_ptrs_of_t,req_metadata.i_block[14],1);

	// cast to uint32_t
	uint32_t ptrs_double[BLOCK_SIZE/sizeof(uint32_t)];
	memcpy(ptrs_double,&double_indr_ptrs_of_t,sizeof(ptrs_double));

	// iterate through every double of triple
	for(uint32_t i = 0; i < BLOCK_SIZE/sizeof(uint32_t); i++){

		if(ptrs_double[i]==0)continue;

		// handle double indirect block
		read_blocks(&indr_ptrs_of_d,ptrs_double[i],1);

		// cast to uint32_t
		uint32_t ptrs_indr[BLOCK_SIZE/sizeof(uint32_t)];
		memcpy(ptrs_indr,&indr_ptrs_of_d,sizeof(ptrs_indr));
		
		// iterate through every indr of double
		for(uint32_t k = 0; k < BLOCK_SIZE / sizeof(uint32_t); k++){

			if(ptrs_indr[k] == 0) continue;

			// handle single indirect block
			read_blocks(&b_ptrs_of_indr,ptrs_indr[k],1);

			// cast to uint32_t
			uint32_t ptrs_direct[BLOCK_SIZE/sizeof(uint32_t)];
			memcpy(ptrs_direct, &b_ptrs_of_indr,sizeof(ptrs_direct));
			
			// iterate through every pointers of indirect
			for(uint32_t j = 0; j < BLOCK_SIZE / sizeof(uint32_t); j++){

				if(ptrs_direct[j] == 0) continue;

				read_blocks(&data_block,ptrs_direct[j],1);

				if(buffer_size_remain / BLOCK_SIZE > 0){
					memcpy(walker_ptr,&data_block,BLOCK_SIZE);
					walker_ptr+=BLOCK_SIZE;
					buffer_size_remain-=BLOCK_SIZE;
				}
				else{
					memcpy(walker_ptr,&data_block,buffer_size_remain);
					walker_ptr+=buffer_size_remain;
					buffer_size_remain-=buffer_size_remain;
				}
				if(buffer_size_remain == 0) return 0;
				
			}

		}

	}

	return 0;
};
