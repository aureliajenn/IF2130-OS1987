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
        
        // DO NOT call ensure_directory_entry - write() already handles this!
        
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
                    
                    // Check for the file we just inserted (not hardcoded "shell")
                    if (entry->name_len == request.name_len && 
                        memcmp(entry->name, request.name, request.name_len) == 0) {
                        found = true;
                    }
                }
                offset += entry->rec_len;
            }
            
            if (!found) {
                printf("⚠ WARNING: '%s' entry not found in directory!\n", request.name);
            } else {
                printf("✓ '%s' entry found in directory\n", request.name);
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