#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/stdlib/string.h"
#include "header/filesystem/ext2.h"

const uint8_t fs_signature[BLOCK_SIZE] = {
	'C', 'o', 'u', 'r', 's', 'e', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ',  ' ',
    	'D', 'e', 's', 'i', 'g', 'n', 'e', 'd', ' ', 'b', 'y', ' ', ' ', ' ', ' ',  ' ',
    	'L', 'a', 'b', ' ', 'S', 'i', 's', 't', 'e', 'r', ' ', 'I', 'T', 'B', ' ',  ' ',
    	'M', 'a', 'd', 'e', ' ', 'w', 'i', 't', 'h', ' ', '<', '3', ' ', ' ', ' ',  ' ',
    	'-', '-', '-', '-', '-', '-', '-', '-', '-', '-', '-', '2', '0', '2', '5', '\n',
    	[BLOCK_SIZE-2] = 'O',
    	[BLOCK_SIZE-1] = 'k',
};

static struct EXT2Superblock ext2_sb;
static struct EXT2BlockGroupDescriptorTable ext2_bgdt;

/* =================== HELPER FUNCTIONS ============================*/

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

uint8_t write_to_dir_table(uint32_t parent_inode, struct EXT2DirectoryEntry* fileEntry){
	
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
		struct EXT2DirectoryEntry* entry = (struct EXT2DirectoryEntry*) &dir_table_entry; 
		while(byte_idx < BLOCK_SIZE){

			entry = (struct EXT2DirectoryEntry*) (dir_table_entry.buf + byte_idx);
		
			// some first fit algorithm 
			uint16_t actual_size = (((8 + entry->name_len) + 3) / 4) * 4;
			uint16_t space_left = entry->rec_len - actual_size;

			if (entry->rec_len == 0){
				space_left = BLOCK_SIZE-byte_idx;
			}
			else if(entry->inode == 0 && entry->rec_len > 0){
				// if inode is 0 but rec_len > 0, then this entry is assumed empty
				// this means that the entry was recently deleted
				space_left = entry->rec_len;
			};

			if(space_left >= fileEntry->rec_len){
				entry->rec_len = actual_size;
				fileEntry->rec_len  = (space_left / 4) * 4;
				if(fileEntry->rec_len > space_left)fileEntry->rec_len = space_left;
				unsigned char* new_entry = (dir_table_entry.buf + byte_idx)+entry->rec_len;
				
				memcpy(new_entry,fileEntry,8+fileEntry->name_len);
				write_blocks(&dir_table_entry,parent_dir.i_block[i],1);
				return 0;
			}

			byte_idx+=entry->rec_len;

			if(entry->rec_len == 0 && space_left < fileEntry->rec_len){
				byte_idx+=space_left;
			}
		}
	}

	memset(&dir_table_entry,0x0,BLOCK_SIZE);

	// handle single indirect block
	if(parent_dir.i_block[12]==0)return 1;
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
			
			// some first fit algorithm 
			uint16_t actual_size = (((8 + entry->name_len) + 3) / 4) * 4;
			uint16_t space_left = entry->rec_len - actual_size;

			if (entry->rec_len == 0){
				space_left = BLOCK_SIZE-byte_idx;
			}
			else if(entry->inode == 0 && entry->rec_len > 0){
				// if inode is 0 but rec_len > 0, then this entry is assumed empty
				// this means that the entry was recently deleted
				space_left = entry->rec_len;
			};

			if(space_left >= fileEntry->rec_len){
				entry->rec_len = actual_size;
				fileEntry->rec_len  = (space_left / 4) * 4;
				if(fileEntry->rec_len > space_left)fileEntry->rec_len = space_left;
				unsigned char* new_entry = (dir_table_entry.buf + byte_idx)+entry->rec_len;
				
				memcpy(new_entry,fileEntry,8+fileEntry->name_len);
				write_blocks(&dir_table_entry,parent_dir.i_block[i],1);
				return 0;
			}

			byte_idx+=entry->rec_len;

			if(entry->rec_len == 0 && space_left < fileEntry->rec_len){
				byte_idx+=space_left;
			}
		}
	}

	memset(&dir_table_entry,0x0,BLOCK_SIZE);
	memset(&b_ptrs_of_indr,0x0,BLOCK_SIZE);

	// handle double indirect block
	if(parent_dir.i_block[13]==0)return 1;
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
				
				// some first fit algorithm 
				uint16_t actual_size = (((8 + entry->name_len) + 3) / 4) * 4;
				uint16_t space_left = entry->rec_len - actual_size;

				if (entry->rec_len == 0){
					space_left = BLOCK_SIZE-byte_idx;
				}
				else if(entry->inode == 0 && entry->rec_len > 0){
					// if inode is 0 but rec_len > 0, then this entry is assumed empty
					// this means that the entry was recently deleted
					space_left = entry->rec_len;
				};

				if(space_left >= fileEntry->rec_len){
					entry->rec_len = actual_size;
					fileEntry->rec_len  = (space_left / 4) * 4;
					if(fileEntry->rec_len > space_left)fileEntry->rec_len = space_left;
					unsigned char* new_entry = (dir_table_entry.buf + byte_idx)+entry->rec_len;
					
					memcpy(new_entry,fileEntry,8+fileEntry->name_len);
					write_blocks(&dir_table_entry,parent_dir.i_block[i],1);
					return 0;
				}

				byte_idx+=entry->rec_len;

				if(entry->rec_len == 0 && space_left < fileEntry->rec_len){
					byte_idx+=space_left;
				}
			}
		}

	}

	memset(&dir_table_entry,0x0,BLOCK_SIZE);
	memset(&b_ptrs_of_indr,0x0,BLOCK_SIZE);
	memset(&indr_ptrs_of_d,0x0,BLOCK_SIZE);

	// handle triple indirect block
	if(parent_dir.i_block[14]==0)return 1;
	read_blocks(&double_indr_ptrs_of_t,parent_dir.i_block[14],1);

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

				read_blocks(&dir_table_entry,ptrs_direct[j],1);
				uint32_t byte_idx = 0;
				struct EXT2DirectoryEntry* entry = (struct EXT2DirectoryEntry*) &dir_table_entry; 
				while(byte_idx < BLOCK_SIZE){

					if (entry->rec_len == 0) break;

					entry = (struct EXT2DirectoryEntry*) (dir_table_entry.buf + byte_idx);

					// write logic
					// some first fit algorithm 
					uint16_t actual_size = (((8 + entry->name_len) + 3) / 4) * 4;
					uint16_t space_left = entry->rec_len - actual_size;

					if (entry->rec_len == 0){
						space_left = BLOCK_SIZE-byte_idx;
					};

					if(space_left >= fileEntry->rec_len){
						entry->rec_len = actual_size;
						fileEntry->rec_len  = (space_left / 4) * 4;
						if(fileEntry->rec_len > space_left)fileEntry->rec_len = space_left;
						unsigned char* new_entry = (dir_table_entry.buf + byte_idx)+entry->rec_len;
						
						memcpy(new_entry,fileEntry,8+fileEntry->name_len);
						write_blocks(&dir_table_entry,parent_dir.i_block[i],1);
						return 0;
					}

					byte_idx+=entry->rec_len;

					if(entry->rec_len == 0 && space_left < fileEntry->rec_len){
						byte_idx+=space_left;
					}
				}
			}

		}

	}

	return 1;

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
			
			// delete logic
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

	// handle single indirect block
	if(parent_dir.i_block[12]==0)return 1;
	read_blocks(&b_ptrs_of_indr,parent_dir.i_block[12],1);

	// cast to uint32_t
	uint32_t ptrs_direct[BLOCK_SIZE/sizeof(uint32_t)];
	memcpy(ptrs_direct, &b_ptrs_of_indr,sizeof(ptrs_direct));
	
	// iterate through every pointers of indirect
	for(uint32_t i = 0; i < BLOCK_SIZE / sizeof(uint32_t); i++){

		if(ptrs_direct[i] == 0) continue;

		read_blocks(&dir_table_entry,ptrs_direct[i],1);
		uint32_t byte_idx = 0;
		struct EXT2DirectoryEntry* prev_entry = NULL;
		struct EXT2DirectoryEntry* entry = (struct EXT2DirectoryEntry*) &dir_table_entry; 
		while(byte_idx < BLOCK_SIZE){

			if (entry->rec_len == 0) break;

			entry = (struct EXT2DirectoryEntry*) (dir_table_entry.buf + byte_idx);
			
			// delete logic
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

	// handle double indirect block
	if(parent_dir.i_block[13]==0)return 1;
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
			struct EXT2DirectoryEntry* prev_entry = NULL;
			struct EXT2DirectoryEntry* entry = (struct EXT2DirectoryEntry*) &dir_table_entry; 
			while(byte_idx < BLOCK_SIZE){

				if (entry->rec_len == 0) break;

				entry = (struct EXT2DirectoryEntry*) (dir_table_entry.buf + byte_idx);
				
				// delete logic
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

	// handle triple indirect block
	if(parent_dir.i_block[14]==0)return 1;
	read_blocks(&double_indr_ptrs_of_t,parent_dir.i_block[14],1);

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

				read_blocks(&dir_table_entry,ptrs_direct[j],1);
				uint32_t byte_idx = 0;
				struct EXT2DirectoryEntry* entry = (struct EXT2DirectoryEntry*) &dir_table_entry; 
				while(byte_idx < BLOCK_SIZE){

					if (entry->rec_len == 0) break;

					struct EXT2DirectoryEntry* prev_entry = NULL;
					entry = (struct EXT2DirectoryEntry*) (dir_table_entry.buf + byte_idx);

					// delete logic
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

	// handle single indirect block
	if(node->i_block[12] == 0){
		 node->i_block[12] = allocate_block();
		 node->i_size+=BLOCK_SIZE;
	}
	else{
		read_blocks(&b_ptrs_of_indr,node->i_block[12],1);
	}

	// cast to uint32_t
	uint32_t ptrs_direct[BLOCK_SIZE/sizeof(uint32_t)];
	memcpy(ptrs_direct, &b_ptrs_of_indr,sizeof(ptrs_direct));
	
	// iterate through every pointers of indirect
	for(uint32_t i = 0; i < BLOCK_SIZE / sizeof(uint32_t); i++){

		if(ptrs_direct[i] == 0){
			ptrs_direct[i] = block_idx;
			node->i_size+=BLOCK_SIZE;
			write_blocks(ptrs_direct,node->i_block[12],1);
			return 0;
		}

		
	}

	memset(&b_ptrs_of_indr,0x0,BLOCK_SIZE);

	// handle double indirect block
	if(node->i_block[13] == 0){
		node->i_block[13] = allocate_block();
		node->i_size+=BLOCK_SIZE;
	}
	else{
		read_blocks(&indr_ptrs_of_d,node->i_block[13],1);
	}

	// cast to uint32_t
	uint32_t ptrs_indr[BLOCK_SIZE/sizeof(uint32_t)];
	memcpy(ptrs_indr,&indr_ptrs_of_d,sizeof(ptrs_indr));
	
	// iterate through every indr of double
	for(uint32_t i = 0; i < BLOCK_SIZE / sizeof(uint32_t); i++){

		if(ptrs_indr[i] == 0){
			ptrs_indr[i] = allocate_block();
			node->i_size+=BLOCK_SIZE;
			write_blocks(ptrs_indr,node->i_block[13],1);

			// init empty indirect block
			struct BlockBuffer empty_indr;
			memset(&empty_indr,0x0,sizeof(empty_indr));
			write_blocks(&empty_indr,ptrs_indr[i],1);
		};

		// handle single indirect block
		read_blocks(&b_ptrs_of_indr,ptrs_indr[i],1);

		// cast to uint32_t
		uint32_t ptrs_direct[BLOCK_SIZE/sizeof(uint32_t)];
		memcpy(ptrs_direct, &b_ptrs_of_indr,sizeof(ptrs_direct));
		
		// iterate through every pointers of indirect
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

	// handle triple indirect block
	if(node->i_block[14] == 0){
		node->i_block[14] = allocate_block();
		node->i_size+=BLOCK_SIZE;
	}
	else{
		read_blocks(&double_indr_ptrs_of_t,node->i_block[14],1);
	}

	// cast to uint32_t
	uint32_t ptrs_double[BLOCK_SIZE/sizeof(uint32_t)];
	memcpy(ptrs_double,&double_indr_ptrs_of_t,sizeof(ptrs_double));

	// iterate through every double of triple
	for(uint32_t i = 0; i < BLOCK_SIZE/sizeof(uint32_t); i++){

		if(ptrs_double[i]==0){
			ptrs_double[i] = allocate_block();
			node->i_size+=BLOCK_SIZE;
			write_blocks(ptrs_double,node->i_block[14],1);

			// init empty double indirect block
			struct BlockBuffer empty_double;
			memset(&empty_double,0x0,sizeof(empty_double));
			write_blocks(&empty_double,ptrs_double[i],1);

		};

		// handle double indirect block
		read_blocks(&indr_ptrs_of_d,ptrs_double[i],1);

		// cast to uint32_t
		uint32_t ptrs_indr[BLOCK_SIZE/sizeof(uint32_t)];
		memcpy(ptrs_indr,&indr_ptrs_of_d,sizeof(ptrs_indr));
		
		// iterate through every indr of double
		for(uint32_t k = 0; k < BLOCK_SIZE / sizeof(uint32_t); k++){

			if(ptrs_indr[k] == 0){
				ptrs_indr[k] = allocate_block();
				node->i_size+=BLOCK_SIZE;
				write_blocks(ptrs_indr,ptrs_double[i],1);

				// init empty single indirect block
				struct BlockBuffer empty_indr;
				memset(&empty_indr,0x0,sizeof(empty_indr));
				write_blocks(&empty_indr,ptrs_indr[i],1);
			}

			// handle single indirect block
			read_blocks(&b_ptrs_of_indr,ptrs_indr[k],1);

			// cast to uint32_t
			uint32_t ptrs_direct[BLOCK_SIZE/sizeof(uint32_t)];
			memcpy(ptrs_direct, &b_ptrs_of_indr,sizeof(ptrs_direct));
			
			// iterate through every pointers of indirect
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

struct EXT2DirectoryEntry new_entry(uint32_t inode, uint8_t name_len, uint8_t file_type, char* name){
	
	uint16_t rec_len = ((name_len + 8) / 4) * 4;

	struct EXT2DirectoryEntry ret;

	memset(&ret,0x0,rec_len);

	ret.inode = inode;
	ret.name_len = name_len;
	ret.file_type = file_type;
	ret.rec_len = rec_len;

	struct EXT2DirectoryEntry* ret_ptr = (struct EXT2DirectoryEntry*) &ret;
	memcpy(ret_ptr->name, name, name_len);


	return ret;

};

/* =================== MEMORY MANAGEMENT FUNCTIONS ============================*/

uint32_t allocate_node(void){
	struct BlockBuffer bb;
	memset(&bb,0x0,sizeof(bb));
	for(uint32_t i = 0; i < GROUPS_COUNT; i++){
		// read inode bitmap to find unoccupied inode
		uint32_t inode_block_id = ext2_bgdt.table[i].bg_inode_bitmap;
		read_blocks(&bb,inode_block_id,1);

		for(uint32_t j = 0; j < INODES_PER_GROUP/8; j++){
			uint8_t inode_byte = bb.buf[j];
			for(int k = 0; k < 8; k++){
				if(((inode_byte >> k) & 0x1) ==0){
					inode_byte |= (0x1 << k);
					bb.buf[j] = inode_byte;
					write_blocks(&bb,ext2_bgdt.table[i].bg_inode_bitmap,1);
					ext2_bgdt.table[i].bg_free_inodes_count--;
					ext2_sb.s_free_inodes_count-=1;
					return((INODES_PER_GROUP*i) + (8*j) + k + 1);
				}
			}
		}
		
	}
	return 0;
};

uint32_t allocate_block(){
	for(uint32_t bgd = 0; bgd < GROUPS_COUNT; bgd++){
		struct BlockBuffer bitmap;
		read_blocks(&bitmap,ext2_bgdt.table[bgd].bg_block_bitmap,1);
		uint32_t block_group_start = bgd*BLOCKS_PER_GROUP;
		for(uint32_t entry = 0; entry < BLOCKS_PER_GROUP/8; entry++){
			uint8_t bm_entry = bitmap.buf[entry];
			for(int bit = 0; bit < 8; bit++){
				if(((bm_entry >> bit) & 1) == 0){
					bm_entry |= (0x1 << bit);
					bitmap.buf[entry] = bm_entry;
					write_blocks(&bitmap,ext2_bgdt.table[bgd].bg_block_bitmap,1);
					ext2_bgdt.table[bgd].bg_free_blocks_count--;
					ext2_sb.s_free_blocks_count -=1;
					return block_group_start + (8*entry) + bit;
				}
			}
		}
	}
	return 0;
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

void write_to_bitmap(struct BlockBuffer *bitmap, uint32_t local_block){
	uint8_t bitmap_byte = local_block/8;
	uint8_t data_byte = bitmap->buf[bitmap_byte];
	uint8_t bitmap_bit = (local_block%8);
	data_byte |= (0x1 << bitmap_bit);
	bitmap->buf[bitmap_byte] = data_byte;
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

	for (uint32_t i = 0; i < BLOCKS_PER_GROUP/8; i++) {
		
		uint8_t byte = bitmap.buf[i];
		
		for (int bit = 0; bit < 8; bit++) {
			
			uint32_t block_in_group = i*8 + bit;
			abs_block = group_start + block_in_group;
			
			if (((byte >> bit) & 1) == 0) {
				if (b_start <= 0) {
					b_start = abs_block;
					fit_len = 1;
				} 
				else {
					fit_len++;
				}
				if (fit_len == n_blocks) {
					break;
				}
			}
			else {
				b_start = 0;
				fit_len = 0;
			}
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
	uint32_t local_table = (local_inode-1)/INODES_PER_GROUP;
	uint32_t entry_table = (local_inode-1)%INODES_PER_TABLE;	
	struct BlockBuffer bb;
	read_blocks(&bb,inode_table_block+local_table,1);
	struct EXT2Inode* inode_ptr = (struct EXT2Inode*)&bb; 
	inode_ptr+=entry_table;
	memcpy(inode_ptr, node, sizeof(struct EXT2Inode));
	write_blocks(&bb,inode_table_block+local_table,1);
	
}

/* =================== MAIN FUNCTION OF EXT32 FILESYSTEM ============================*/

void create_ext2(void)
{
	// Initialize block buffer structure to be reused
	struct BlockBuffer buffer;
	memset(&buffer, 0, BLOCK_SIZE);

	// for paddings
	memset(&buffer, 0, BLOCK_SIZE);
	write_blocks(&buffer, 1, 1);

	// writing fs_signature to boot record
	write_blocks(fs_signature, BOOT_SECTOR, 1);

	// ext2_sb initialization
	ext2_sb.s_inodes_count = INODES_PER_GROUP * GROUPS_COUNT;
	ext2_sb.s_blocks_count = BLOCKS_PER_GROUP * GROUPS_COUNT;
	ext2_sb.s_r_blocks_count = 0;					      // Assume no superuser
	ext2_sb.s_free_blocks_count = ext2_sb.s_blocks_count - 20 - (18 * 7); // Assume superblock and bgdt is only at block group 0
	ext2_sb.s_free_inodes_count = ext2_sb.s_inodes_count;		      // Assume when starting it's all free
	ext2_sb.s_first_data_block = 2;					      // The superblock is located at the 1024th byte so it's probably 2
	ext2_sb.s_first_ino = 1;					      // set to 1 indicating root node (maybe)
	ext2_sb.s_blocks_per_group = BLOCKS_PER_GROUP;
	ext2_sb.s_frags_per_group = BLOCKS_PER_GROUP; // i think ext2 doesn't need this, ext4 might need this tho
	ext2_sb.s_magic = EXT2_SUPER_MAGIC;
	ext2_sb.s_inodes_per_group = INODES_PER_GROUP;
	ext2_sb.s_prealloc_blocks = 16;	    // 16 blocks first
	ext2_sb.s_prealloc_dir_blocks = 16; // 16 blocks first

	// ext2_bgdt initialization
	for (uint32_t i = 0; i < GROUPS_COUNT; i++)
	{
		if (i == 0)
		{
			ext2_bgdt.table[0].bg_block_bitmap = 4;
			ext2_bgdt.table[0].bg_free_blocks_count = BLOCKS_PER_GROUP - 2 - 1 - 1 - 1 - 1 - 16;
			ext2_bgdt.table[0].bg_free_blocks_count -= 1; // root directory
		}
		else
		{
			ext2_bgdt.table[i].bg_block_bitmap = (i * 1024);
			ext2_bgdt.table[i].bg_free_blocks_count = 1024 - 1 - 1 - 16;
		}
		ext2_bgdt.table[i].bg_inode_bitmap = ext2_bgdt.table[i].bg_block_bitmap + 1;
		ext2_bgdt.table[i].bg_inode_table = ext2_bgdt.table[i].bg_block_bitmap + 2;
		ext2_bgdt.table[i].bg_free_inodes_count = INODES_PER_GROUP;
		ext2_bgdt.table[i].bg_used_dirs_count = 0;
		// Ignore the initialization below :D
		ext2_bgdt.table[i].bg_pad = 0b1111111111111111;
		ext2_bgdt.table[i].bg_reserved[0] = 0b11111111111111111111111111111111;
		ext2_bgdt.table[i].bg_reserved[1] = 0b11111111111111111111111111111111;
		ext2_bgdt.table[i].bg_reserved[2] = 0b11111111111111111111111111111111;
	}

	// Initializing block group 0
	memcpy(&buffer, &ext2_sb, sizeof(ext2_sb));
	write_blocks(&buffer, 2, 1);
	memset(&buffer, 0x0, BLOCK_SIZE);
	memcpy(&buffer, &ext2_bgdt, sizeof(ext2_bgdt));
	write_blocks(&buffer, 3, 1);

	// write the block & inode bitmap for group 0
	// 20 blocks used in this group
	// 1 block used for root directory
	// 2 bytes of boot sector is considered
	uint8_t bitmap[BLOCK_SIZE];
	memset(bitmap, 0x0, BLOCK_SIZE);
	bitmap[0] = 0b11111111;
	bitmap[1] = 0b11111111;
	bitmap[2] = 0b01111111;
	write_blocks(bitmap, 4, 1);
	
	// 1 Inode bitmap is used for root
	// root directory is located at inode 2 (refer to makefile section insert-shell)
	bitmap[0] = 0b10;
	bitmap[1] = 0x0;
	bitmap[2] = 0x0;
	write_blocks(bitmap,5,1);

	// initialize empty blocks for inode table usage
	for (uint32_t i = 6; i < 6 + 16; i++)
	{
		memset(&buffer, 0x0, BLOCK_SIZE);
		write_blocks(&buffer, i, 1);
	}

	// initialize empty blocks for data blocks
	for (uint32_t i = 22; i < (uint32_t)ext2_bgdt.table[0].bg_free_blocks_count + 22; i++)
	{
		memset(&buffer, 0x0, BLOCK_SIZE);
		write_blocks(&buffer, i, 1);
	}

	// initializing the rest for group 1 - 7
	// the declarations below are for block bitmap, inode bitmap is considered empty
	bitmap[0] = 0b11111111;
	bitmap[1] = 0b11111111;
	bitmap[2] = 0b00000011;
	for (uint32_t i = 1; i < GROUPS_COUNT; i++)
	{
		uint32_t lba = 1024 * i;
		write_blocks(bitmap, lba, 1);
		memset(&buffer, 0x0, BLOCK_SIZE);
		write_blocks(&buffer, ext2_bgdt.table[i].bg_inode_bitmap, 1);
		for (uint32_t j = ext2_bgdt.table[i].bg_inode_table; j < ext2_bgdt.table[i].bg_inode_table + 16; j++)
		{
			memset(&buffer, 0, BLOCK_SIZE);
			write_blocks(&buffer, j, 1);
		}
		for (uint32_t j = ext2_bgdt.table[i].bg_inode_table+16; j < (uint32_t)ext2_bgdt.table[i].bg_free_blocks_count + ext2_bgdt.table[i].bg_inode_table+16; j++)
		{
			memset(&buffer, 0, BLOCK_SIZE);
			write_blocks(&buffer, j, 1);
		}
	}

	// Initialize Root Directory Inode
	struct EXT2Inode root_inode = {
	    .i_mode = EXT2_S_IFDIR,
	    .i_size = BLOCK_SIZE,
	    .i_blocks = 1,
	    .i_block[0] = 22,
	    .i_next_inode = 0
	    };

	memset(&buffer, 0x0, BLOCK_SIZE);
	// root directory is located at inode 2
	memcpy(buffer.buf + sizeof(struct EXT2Inode), &root_inode, sizeof(root_inode));
	write_blocks(&buffer, ext2_bgdt.table[0].bg_inode_table, 1);

	// inode 2 is root inode
	init_directory_table(&root_inode,2,2);
}

void initialize_filesystem_ext2(void)
{
	if (is_empty_storage())
	{
		create_ext2();
	}
	else
	{
		struct BlockBuffer buffer;
		memset(&buffer, 0x0, BLOCK_SIZE);
		read_blocks(&buffer, 2, 1);
		memcpy(&ext2_sb, &buffer, sizeof(ext2_sb));
		memset(&buffer, 0x0, BLOCK_SIZE);
		read_blocks(&buffer, 3, 1);
		memcpy(&ext2_bgdt, &buffer, sizeof(ext2_bgdt));
	}
};

bool is_empty_storage(void)
{
	uint8_t boot_sector[BLOCK_SIZE];
	read_blocks(boot_sector, BOOT_SECTOR, 1);
	if (memcmp(boot_sector, fs_signature, BLOCK_SIZE) != 0)
	{
		return true;
	}
	else
	{
		return false;
	}
}

void sync_sb_bgdt(void)
{
	struct BlockBuffer buffer;
	memset(&buffer, 0x0, BLOCK_SIZE);
	memcpy(&buffer, &ext2_sb, sizeof(ext2_sb));
	write_blocks(&buffer, 2, 1);
	memset(&buffer, 0x0, BLOCK_SIZE);
	memcpy(&buffer, &ext2_bgdt, sizeof(ext2_bgdt));
	write_blocks(&buffer, 3, 1);
}

/* =============================== CRUD FUNC ======================================== */


int8_t read_directory(struct EXT2DriverRequest *request){

	// if inode is not in range
	if(request->parent_inode <= 0 || request->parent_inode > INODES_PER_GROUP*GROUPS_COUNT){
		return 3;
	};

	// check if inode is a directory
	if(!if_dir_exist(request->parent_inode))return 3;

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


int8_t write(struct EXT2DriverRequest *request){

	// read the dir table first, implement!
	
	// if inode is not in range
	if(request->parent_inode <= 0 || request->parent_inode > INODES_PER_GROUP*GROUPS_COUNT){
		return 2;
	};

	// check if parent inode is a directory
	if(!if_dir_exist(request->parent_inode))return 2;
	
	// check if file exists already
	bool is_valid_file = true;
	uint32_t if_file_exists = find_entry_inode(request, &is_valid_file); 
	if(if_file_exists!=0)return 1;

	uint32_t inode_idx = allocate_node();
	uint32_t bgd = inode_to_bgd(inode_idx);
	uint32_t inode_local = inode_to_local(inode_idx);
	uint32_t i_table_entry = (inode_local-1) / INODES_PER_TABLE;
	uint32_t i_entry = (inode_local-1)%INODES_PER_TABLE;

	struct BlockBuffer i_table;
	memset(&i_table,0x0,sizeof(struct BlockBuffer));
	read_blocks(&i_table,ext2_bgdt.table[bgd].bg_inode_table+i_table_entry,1);

	struct EXT2Inode* inode_entries = (struct EXT2Inode* )&i_table;
	inode_entries+=i_entry;

	struct EXT2Inode inode;
	memset(&inode,0x0,sizeof(inode));
	inode.i_mode = request->is_directory ? EXT2_S_IFDIR : EXT2_S_IFREG;
	inode.i_size = request->buffer_size;

	uint32_t max_free = 0;
	uint32_t prefered_bgd = 0;

	// find bgd with most empty blocks first
	for(uint32_t i = 0; i < GROUPS_COUNT; i++){
		if(max_free < ext2_bgdt.table[i].bg_free_blocks_count){
			max_free = ext2_bgdt.table[i].bg_free_blocks_count;
			prefered_bgd = i;
		}
	}

	if(request->is_directory){
		ext2_bgdt.table[inode_idx].bg_used_dirs_count+=1;
		inode.i_block[0] = allocate_block();
		init_directory_table(&inode,inode_idx,request->parent_inode);
	}
	else{
		allocate_node_blocks(request->buf, &inode, prefered_bgd);
	}
	

	// FIXED BUFFER OVERFLOW FROM MEMCPY 
	if(i_entry > INODES_PER_TABLE){
		i_table_entry+=1;
		i_entry=0;
		memset(&i_table,0x0,sizeof(struct BlockBuffer));
		read_blocks(&i_table,ext2_bgdt.table[bgd].bg_inode_table+i_table_entry,1);
		inode_entries = (struct EXT2Inode* )&i_table;
	}
	else{	
		memcpy(inode_entries,&inode,sizeof(struct EXT2Inode));
	}
	write_blocks(&i_table,ext2_bgdt.table[bgd].bg_inode_table+i_table_entry,1);

	struct EXT2DirectoryEntry req_entry;
	memset(&req_entry,0x0,sizeof(struct EXT2DirectoryEntry));
	req_entry = new_entry(inode_idx,request->name_len,request->is_directory ? EXT2_FT_DIR : EXT2_FT_REG_FILE, request->name);

	uint8_t write_result = write_to_dir_table(request->parent_inode,&req_entry);

	if(write_result == 0){
		sync_sb_bgdt();
		return 0;
	}
	else if(write_result == 1){
		uint32_t new_block_idx = allocate_block();
		struct EXT2Inode parent_inode_entry = get_inode(request->parent_inode);
		if (update_node_directory(&parent_inode_entry,new_block_idx) == -1){
			return -1;
		}else{
			sync_node(&parent_inode_entry,request->parent_inode);
		}
		struct BlockBuffer dir_entry;
		memset(&dir_entry, 0x0, BLOCK_SIZE);
		uint32_t actual_size = req_entry.rec_len;
		req_entry.rec_len = BLOCK_SIZE;
		memcpy(&dir_entry,&req_entry,actual_size);
		write_blocks(&dir_entry,new_block_idx,1);
		sync_sb_bgdt();
		return 0;
	}

	return -1;

};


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
				if(i == 0){
					struct BlockBuffer bb;
					read_blocks(&bb,req_metadata.i_block[i],1);

					uint8_t* walker_ptr = (uint8_t*)&bb;
					uint32_t byte_idx = 0;
					struct EXT2DirectoryEntry* entry = (struct EXT2DirectoryEntry*)walker_ptr;

					char this_dir = '.';
					char* parent_dir = "..";

					while(byte_idx<BLOCK_SIZE){
						entry = (struct EXT2DirectoryEntry*) walker_ptr;
						if(memcmp(entry->name,parent_dir,2) == 0 || memcmp(entry->name,&this_dir,1) == 0){
							walker_ptr+=entry->rec_len;
							byte_idx+=entry->rec_len;
						}
						else if(entry->inode != 0){
							return 2;
						}
					}
				}
				else{
					return 2;
				}
			}
		}
	}

	deallocate_node(inode_req);
	delete_dir_entry(request.parent_inode,inode_req);

	sync_sb_bgdt();

	return 0;	
}