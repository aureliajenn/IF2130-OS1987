#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "header/filesystem/ext2.h"
#include "header/driver/disk.h"
#include "header/stdlib/string.h"

// Global variable
uint8_t *image_storage;
uint8_t *file_buffer;

// Function declarations
extern void initialize_filesystem_ext2(void);
extern int8_t write(struct EXT2DriverRequest *request);
extern int8_t read(struct EXT2DriverRequest *request);
extern int8_t read_directory(struct EXT2DriverRequest *request);
extern struct EXT2Inode get_inode(uint32_t inode);

void read_blocks(void *ptr, uint32_t logical_block_address, uint8_t block_count) {
    for (int i = 0; i < block_count; i++) {
        memcpy(
            (uint8_t*) ptr + BLOCK_SIZE*i, 
            image_storage + BLOCK_SIZE*(logical_block_address+i), 
            BLOCK_SIZE
        );
    }
}

void write_blocks(const void *ptr, uint32_t logical_block_address, uint8_t block_count) {
    for (int i = 0; i < block_count; i++) {
        memcpy(
            image_storage + BLOCK_SIZE*(logical_block_address+i), 
            (uint8_t*) ptr + BLOCK_SIZE*i, 
            BLOCK_SIZE
        );
    }
}
// Improved manual directory entry creation
void ensure_directory_entry(uint32_t parent_inode, const char* name, uint8_t name_len) {
    printf("  Ensuring directory entry for '%s'...\n", name);
    
    struct EXT2Inode parent_dir = get_inode(parent_inode);
    
    if (parent_dir.i_block[0] == 0) {
        printf("  ✗ No directory block available (i_block[0] = 0)\n");
        printf("  Parent inode %u might not be initialized properly\n", parent_inode);
        return;
    }
    
    printf("  Reading directory block %u...\n", parent_dir.i_block[0]);
    
    // Allocate buffer safely
    uint8_t *dir_buf = malloc(BLOCK_SIZE);
    if (!dir_buf) {
        printf("  ✗ Cannot allocate buffer\n");
        return;
    }
    
    read_blocks(dir_buf, parent_dir.i_block[0], 1);
    
    // Check if entry already exists
    uint32_t offset = 0;
    uint32_t existing_inode = 0;
    
    printf("  Checking existing entries...\n");
    while (offset + 8 <= BLOCK_SIZE) {
        struct EXT2DirectoryEntry* entry = (struct EXT2DirectoryEntry*)(dir_buf + offset);
        
        if (entry->rec_len < 8 || entry->rec_len > BLOCK_SIZE - offset) {
            printf("  Invalid rec_len=%u at offset=%u, stopping\n", entry->rec_len, offset);
            break;
        }
        
        if (entry->inode != 0 && entry->name_len == name_len && 
            entry->name_len <= 255 &&
            memcmp(entry->name, name, name_len) == 0) {
            existing_inode = entry->inode;
            printf("  ✓ Entry already exists (inode %u)\n", existing_inode);
            free(dir_buf);
            return;
        }
        
        offset += entry->rec_len;
    }
    
    // Find shell inode
    uint32_t possible_inodes[] = {3, 4, 5, 6, 7, 8};
    uint32_t shell_inode = 0;
    
    for (int i = 0; i < 6; i++) {
        struct EXT2Inode test_inode = get_inode(possible_inodes[i]);
        if (test_inode.i_mode == EXT2_S_IFREG && test_inode.i_size > 0) {
            shell_inode = possible_inodes[i];
            printf("  Found shell data at inode %u\n", shell_inode);
            break;
        }
    }
    
    if (shell_inode == 0) {
        printf("  ✗ Could not find shell inode\n");
        free(dir_buf);
        return;
    }
    
    // Find last valid entry
    offset = 0;
    uint32_t last_offset = 0;
    
    while (offset + 8 <= BLOCK_SIZE) {
        struct EXT2DirectoryEntry* entry = (struct EXT2DirectoryEntry*)(dir_buf + offset);
        
        if (entry->rec_len < 8 || entry->rec_len > BLOCK_SIZE - offset) {
            break;
        }
        
        if (entry->inode != 0) {
            last_offset = offset;
        }
        
        offset += entry->rec_len;
    }
    
    struct EXT2DirectoryEntry* last_entry = (struct EXT2DirectoryEntry*)(dir_buf + last_offset);
    
    // Calculate actual size
    uint16_t actual = 8 + last_entry->name_len;
    actual = (actual + 3) & ~3;
    
    uint16_t old_rec_len = last_entry->rec_len;
    uint16_t free_space = old_rec_len - actual;
    uint16_t needed = 8 + name_len;
    needed = (needed + 3) & ~3;
    
    if (free_space < needed) {
        printf("  ✗ Not enough space (need %u, have %u)\n", needed, free_space);
        free(dir_buf);
        return;
    }
    
    // Split entry
    last_entry->rec_len = actual;
    
    uint32_t new_offset = last_offset + actual;
    struct EXT2DirectoryEntry* new_entry = (struct EXT2DirectoryEntry*)(dir_buf + new_offset);
    
    memset(new_entry, 0, free_space);
    new_entry->inode = shell_inode;
    new_entry->name_len = name_len;
    new_entry->file_type = EXT2_FT_REG_FILE;
    new_entry->rec_len = free_space;
    memcpy(new_entry->name, name, name_len);
    
    // Write back
    write_blocks(dir_buf, parent_dir.i_block[0], 1);
    
    printf("  ✓ Created entry at offset %u (rec_len=%u)\n", new_offset, free_space);
    
    free(dir_buf);
}

int main(int argc, char *argv[]) {
    if (argc < 4) {
        fprintf(stderr, "Usage: ./inserter <file> <parent_inode> <disk_image>\n");
        exit(1);
    }

    printf("=== EXT2 File Inserter ===\n");
    printf("File: %s\n", argv[1]);
    printf("Parent inode: %s\n", argv[2]);
    printf("Disk image: %s\n", argv[3]);

    // Allocate memory
    image_storage = malloc(4*1024*1024);
    file_buffer   = malloc(4*1024*1024);
    
    if (!image_storage || !file_buffer) {
        fprintf(stderr, "Error: Cannot allocate memory\n");
        exit(1);
    }

    // Read disk image
    FILE *fptr = fopen(argv[3], "rb");
    if (!fptr) {
        fprintf(stderr, "Error: Cannot open disk image '%s'\n", argv[3]);
        exit(1);
    }
    
    size_t disk_read = fread(image_storage, 1, 4*1024*1024, fptr);
    fclose(fptr);
    printf("Disk image loaded: %zu bytes\n", disk_read);

    // Read target file
    FILE *fptr_target = fopen(argv[1], "rb");
    size_t filesize = 0;
    
    if (!fptr_target) {
        fprintf(stderr, "Error: Cannot open file '%s'\n", argv[1]);
        exit(1);
    }
    
    filesize = fread(file_buffer, 1, 4*1024*1024, fptr_target);
    fclose(fptr_target);
    
    printf("File loaded: %zu bytes\n", filesize);

    // Initialize EXT2 filesystem
    printf("\nInitializing EXT2 filesystem...\n");
    initialize_filesystem_ext2();

    // Prepare write request
    struct EXT2DriverRequest request;
    memset(&request, 0, sizeof(request));
    
    request.buf = file_buffer;
    request.buffer_size = filesize;
    request.name = argv[1];
    request.name_len = strlen(argv[1]);
    request.is_directory = false;
    sscanf(argv[2], "%u", &request.parent_inode);

    printf("\nFile info:\n");
    printf("  Name: %s\n", request.name);
    printf("  Name length: %u\n", request.name_len);
    printf("  Size: %u bytes\n", request.buffer_size);
    printf("  Parent inode: %u\n", request.parent_inode);
    printf("  Is directory: %s\n", request.is_directory ? "yes" : "no");

    // Write file to filesystem
    printf("\nWriting file to filesystem...\n");
    int retcode = write(&request);
    printf("Write returned: %d\n", retcode);

    if (retcode == 0) {
        printf("✓ SUCCESS: File written successfully\n");
        printf("\n=== Ensuring directory entry ===\n");
        ensure_directory_entry(request.parent_inode, request.name, request.name_len);
        // Verify directory entry
        printf("\n=== Verifying directory entry ===\n");
        struct EXT2DriverRequest verify_dir = {
            .buf = malloc(BLOCK_SIZE),
            .parent_inode = request.parent_inode,
            .buffer_size = BLOCK_SIZE,
        };
        
        int dir_ret = read_directory(&verify_dir);
        printf("Directory read result: %d\n", dir_ret);
        
        if (dir_ret == 0) {
            uint32_t offset = 0;
            bool found = false;
            while (offset < BLOCK_SIZE) {
                struct EXT2DirectoryEntry* entry = (struct EXT2DirectoryEntry*)(verify_dir.buf + offset);
                if (entry->rec_len == 0) break;
                
                if (entry->inode != 0 && entry->name_len > 0) {
                    printf("  Found: '");
                    for (int i = 0; i < entry->name_len; i++) {
                        printf("%c", entry->name[i]);
                    }
                    printf("' -> inode %u\n", entry->inode);
                    
                    if (entry->name_len == 5 && memcmp(entry->name, "shell", 5) == 0) {
                        found = true;
                    }
                }
                offset += entry->rec_len;
            }
            
            if (!found) {
                printf("⚠ WARNING: Shell entry not found in directory!\n");

            } else {
                printf("✓ Shell entry found in directory\n");
            }
        }
        
        free(verify_dir.buf);
    } else {
        printf("✗ ERROR: Write failed (code %d)\n", retcode);
    }

    // Write disk image back
    printf("\nWriting disk image...\n");
    fptr = fopen(argv[3], "wb");
    if (!fptr) {
        fprintf(stderr, "Error: Cannot write disk image\n");
        exit(1);
    }
    
    size_t written = fwrite(image_storage, 1, 4*1024*1024, fptr);
    fclose(fptr);
    
    printf("Disk image written: %zu bytes\n", written);

    // Final verification
    printf("\n=== Verification ===\n");
    
    // Read storage back
    fptr = fopen(argv[3], "rb");
    fread(image_storage, 1, 4*1024*1024, fptr);
    fclose(fptr);
    
    // Re-initialize filesystem
    initialize_filesystem_ext2();
    
    struct EXT2DriverRequest verify_req = request;
    uint8_t *verify_buf = malloc(4*1024*1024);
    verify_req.buf = verify_buf;
    
    // Actually read the file for verification
    retcode = read(&verify_req);
    if (retcode == 0) {
        printf("✓ Verification: File can be read from disk\n");
        printf("  Read %u bytes\n", verify_req.buffer_size);
        
        if (memcmp(file_buffer, verify_buf, filesize) == 0) {
            printf("✓ Content verification: PASSED\n");
        } else {
            printf("⚠ Content verification: Content mismatch\n");
        }
    } else {
        printf("✗ Verification FAILED (code %d)\n", retcode);
    }
    
    free(verify_buf);
    free(image_storage);
    free(file_buffer);
    
    printf("\n=== Done ===\n");
    return (retcode == 0) ? 0 : 1;
}