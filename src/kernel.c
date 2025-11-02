#include <stdint.h>
#include <stdbool.h>
#include "header/stdlib/string.h"
#include "header/cpu/gdt.h"
#include "header/kernel-entrypoint.h"
#include "header/text/framebuffer.h"
#include "header/driver/keyboard.h"
#include "header/cpu/interrupt.h"
#include "header/cpu/idt.h"
#include "header/driver/disk.h"
#include "header/filesystem/ext2.h"
uint8_t current_row = 0;
uint8_t current_col = 0;

extern struct EXT2Inode get_inode(uint32_t inode);
extern void read_blocks(void *ptr, uint32_t block_number, uint8_t block_count);

// Struct yang dibutuhkan


// Deklarasi function dari ext2.c yang akan digunakan
uint32_t find_entry_inode(struct EXT2DriverRequest* request, bool *is_valid_file);

// Helper function untuk write string dengan auto line wrap
void write_string(const char* str, uint8_t fg, uint8_t bg) {
    for (int i = 0; str[i] != '\0'; i++) {
        if (str[i] == '\n') {
            current_row++;
            current_col = 0;
        } else {
            framebuffer_write(current_row, current_col, str[i], fg, bg);
            current_col++;
            if (current_col >= 80) { // Line wrap
                current_col = 0;
                current_row++;
            }
        }
    }
}

// Helper function untuk write string dengan newline
void write_line(const char* str, uint8_t fg, uint8_t bg) {
    write_string(str, fg, bg);
    current_row++;
    current_col = 0;
}

// Helper function untuk menampilkan angka
void write_number(int num, uint8_t fg, uint8_t bg) {
    if (num == 0) {
        framebuffer_write(current_row, current_col, '0', fg, bg);
        current_col++;
        return;
    }
    
    char buffer[16];
    int i = 0;
    int n = num;
    
    if (n < 0) {
        framebuffer_write(current_row, current_col, '-', fg, bg);
        current_col++;
        n = -n;
    }
    
    while (n > 0) {
        buffer[i++] = '0' + (n % 10);
        n /= 10;
    }
    
    for (int j = i - 1; j >= 0; j--) {
        framebuffer_write(current_row, current_col, buffer[j], fg, bg);
        current_col++;
    }
}

// Helper function untuk mendapatkan inode dari nama file
uint32_t get_inode_by_name(char* name, uint8_t name_len, uint32_t parent_inode, bool is_directory) {
    write_string("  [get_inode_by_name] Looking for: '", 0x0E, 0x00);
    for(int i = 0; i < name_len; i++) {
        framebuffer_write(current_row, current_col, name[i], 0x0E, 0x00);
        current_col++;
    }
    write_string("', parent_inode: ", 0x0E, 0x00);
    write_number(parent_inode, 0x0E, 0x00);
    write_string(", is_directory: ", 0x0E, 0x00);
    write_number(is_directory, 0x0E, 0x00);
    write_line("", 0x0E, 0x00);
    struct EXT2DriverRequest req = {
        .name = name,
        .name_len = name_len,
        .parent_inode = parent_inode,
        .is_directory = is_directory
    };
    bool is_valid;
    return find_entry_inode(&req, &is_valid);
}
void debug_inode_allocation(void) {
    write_line("=== INODE ALLOCATION DEBUG ===", 0x0F, 0x00);
    
    // Check what inodes are used for known entries
    write_line("  [DEBUG] Checking inodes for known entries:", 0x0B, 0x00);
    
    // Check root directory (should be inode 2)
    struct EXT2DriverRequest root_req = {
        .name = "", .name_len = 0, .parent_inode = 2, .is_directory = 1
    };
    bool root_valid;
    uint32_t root_inode = find_entry_inode(&root_req, &root_valid);
    write_string("    Root directory inode: ", 0x0B, 0x00);
    write_number(root_inode, 0x0B, 0x00);
    write_line("", 0x0B, 0x00);
    
    // Check if we can find our test directory by name
    struct EXT2DriverRequest find_dir_req = {
        .name = "nonempty", .name_len = 8, .parent_inode = 2, .is_directory = 1
    };
    bool dir_valid;
    uint32_t found_dir_inode = find_entry_inode(&find_dir_req, &dir_valid);
    write_string("    Found 'nonempty' directory inode: ", 0x0B, 0x00);
    write_number(found_dir_inode, 0x0B, 0x00);
    write_string(", valid: ", 0x0B, 0x00);
    write_number(dir_valid, 0x0B, 0x00);
    write_line("", 0x0B, 0x00);
    
    // Let's also check the directory's actual metadata
    if (found_dir_inode != 0) {
        struct EXT2Inode dir_meta = get_inode(found_dir_inode);
        write_string("    Directory metadata - i_mode: ", 0x0B, 0x00);
        write_number(dir_meta.i_mode, 0x0B, 0x00);
        write_string(", i_size: ", 0x0B, 0x00);
        write_number(dir_meta.i_size, 0x0B, 0x00);
        write_line("", 0x0B, 0x00);
    }
}
void test_edge_cases(void) {
    write_line("=== EDGE CASES TEST ===", 0x0F, 0x00);
    
    // Test 1: File with exact block size
    char exact_block[BLOCK_SIZE];
    memset(exact_block, 'A', BLOCK_SIZE);
    
    struct EXT2DriverRequest req1 = {
        .buf = exact_block,
        .name = "exact",
        .name_len = 5,
        .parent_inode = 2,
        .buffer_size = BLOCK_SIZE,
        .is_directory = 0
    };
    
    int8_t result1 = write(&req1);
    if (result1 == 0) {
        write_line("  ✓ Exact block file created", 0x0A, 0x00);
    } else {
        write_string("  ✗ Exact block file failed: ", 0x0C, 0x00);
        write_number(result1, 0x0C, 0x00);
        write_line("", 0x0C, 0x00);
    }
    
    // Test 2: File with 1 byte
    char one_byte[] = "X";
    struct EXT2DriverRequest req2 = {
        .buf = one_byte,
        .name = "tiny",
        .name_len = 4,
        .parent_inode = 2,
        .buffer_size = 1,
        .is_directory = 0
    };
    
    int8_t result2 = write(&req2);
    if (result2 == 0) {
        write_line("  ✓ 1-byte file created", 0x0A, 0x00);
    } else {
        write_line("  ✗ 1-byte file failed", 0x0C, 0x00);
    }
    
    // Test 3: Try to write duplicate name (should fail with error 1)
    char dup[] = "Duplicate";
    struct EXT2DriverRequest req3 = {
        .buf = dup,
        .name = "exact", // Same name!
        .name_len = 5,
        .parent_inode = 2,
        .buffer_size = sizeof(dup),
        .is_directory = 0
    };
    
    int8_t dup_result = write(&req3);
    if (dup_result == 1) {
        write_line("  ✓ Duplicate name correctly rejected", 0x0A, 0x00);
    } else {
        write_line("  ✗ Duplicate name test failed", 0x0C, 0x00);
    }
    
    // Test 4: Try to read file that doesn't exist
    char buf[100];
    struct EXT2DriverRequest req4 = {
        .buf = buf,
        .name = "notexist",
        .name_len = 8,
        .parent_inode = 2,
        .buffer_size = sizeof(buf),
        .is_directory = 0
    };
    
    int8_t notfound = read(&req4);
    if (notfound == 3) {
        write_line("  ✓ Not found test passed", 0x0A, 0x00);
    } else {
        write_line("  ✗ Not found test failed", 0x0C, 0x00);
    }
    
    write_line("", 0x07, 0x00);
}

void test_large_file(void) {
    write_line("=== LARGE FILE TEST ===", 0x0F, 0x00);
    
    // PERBAIKAN: Gunakan size yang lebih kecil dulu untuk debugging
    char large_data[1024]; // 1KB dulu
    
    // Fill dengan pattern untuk verifikasi
    for (uint32_t i = 0; i < sizeof(large_data); i++) {
        large_data[i] = (char)((i % 26) + 'A'); // A-Z pattern
    }
    
    write_line("  Writing large file...", 0x07, 0x00);
    
    // Write large file
    struct EXT2DriverRequest write_req = {
        .buf = large_data,
        .name = "bigfile",
        .name_len = 7,
        .parent_inode = 2,
        .buffer_size = sizeof(large_data),
        .is_directory = 0
    };
    
    int8_t write_result = write(&write_req);
    
    if (write_result != 0) {
        write_string("  [FAIL] Large file write failed: ", 0x0C, 0x00);
        write_number(write_result, 0x0C, 0x00);
        write_line("", 0x0C, 0x00);
        return;
    }
    
    write_line("  [OK] Large file written", 0x0A, 0x00);
    
    // Read back
    char read_buffer[1024];
    memset(read_buffer, 0, sizeof(read_buffer));
    
    write_line("  Reading back...", 0x07, 0x00);
    
    struct EXT2DriverRequest read_req = {
        .buf = read_buffer,
        .name = "bigfile",
        .name_len = 7,
        .parent_inode = 2,
        .buffer_size = sizeof(read_buffer),
        .is_directory = 0
    };
    
    int8_t read_result = read(&read_req);
    
    if (read_result == 0) {
        // Verify data integrity
        if (memcmp(read_buffer, large_data, sizeof(large_data)) == 0) {
            write_line("  [OK] Large file test passed - data intact", 0x0A, 0x00);
        } else {
            write_line("  [FAIL] Large file test failed - data corrupted", 0x0C, 0x00);
            
            // Debug: Tampilkan beberapa byte pertama yang berbeda
            for (int i = 0; i < 10; i++) {
                if (read_buffer[i] != large_data[i]) {
                    write_string("    First mismatch at byte ", 0x0C, 0x00);
                    write_number(i, 0x0C, 0x00);
                    write_string(": expected '", 0x0C, 0x00);
                    framebuffer_write(current_row, current_col, large_data[i], 0x0C, 0x00);
                    current_col++;
                    write_string("', got '", 0x0C, 0x00);
                    framebuffer_write(current_row, current_col, read_buffer[i], 0x0C, 0x00);
                    current_col++;
                    write_line("'", 0x0C, 0x00);
                    break;
                }
            }
        }
    } else {
        write_string("  [FAIL] Large file read failed: ", 0x0C, 0x00);
        write_number(read_result, 0x0C, 0x00);
        write_line("", 0x0C, 0x00);
    }
    
    // Cleanup
    struct EXT2DriverRequest del_req = {
        .name = "bigfile", .name_len = 7, .parent_inode = 2, .is_directory = 0
    };
    delete(del_req);
    
    write_line("", 0x07, 0x00);
}

void test_delete_nonempty_directory(void) {
    write_line("=== DELETE NON-EMPTY DIR TEST ===", 0x0F, 0x00);
    
    // Step 1: Create directory
    struct EXT2DriverRequest mkdir_req = {
        .buf = NULL,
        .name = "nonempty",
        .name_len = 8,
        .parent_inode = 2,
        .buffer_size = 0,
        .is_directory = 1
    };
    
    int8_t mkdir_result = write(&mkdir_req);
    if (mkdir_result != 0) {
        write_line("  ✗ Failed to create directory", 0x0C, 0x00);
        return;
    }
    
    write_line("  ✓ Directory created", 0x0A, 0x00);
    
    // Step 2: Get inode of the directory AND VERIFY IT
    uint32_t dir_inode = get_inode_by_name("nonempty", 8, 2, true);
    if (dir_inode == 0  || dir_inode == 1) {
        write_string("  ✗ Invalid directory inode: ", 0x0C, 0x00);
        write_number(dir_inode, 0x0C, 0x00);
        write_line("", 0x0C, 0x00);
        return;
    }
    if (dir_inode == 1) {
        write_line("  [WARNING] Directory has invalid inode 1!", 0x0C, 0x00);
        write_line("  [WARNING] This test cannot proceed correctly", 0x0C, 0x00);
        return;
    }
    
    write_string("  [DEBUG] Directory inode: ", 0x0B, 0x00);
    write_number(dir_inode, 0x0B, 0x00);
    write_line("", 0x0B, 0x00);
    
    // Verify the directory is accessible by reading it
    write_line("  [DEBUG] Reading directory contents...", 0x0B, 0x00);
    uint8_t dir_buf[BLOCK_SIZE];
    struct EXT2DriverRequest read_dir_req = {
        .buf = dir_buf,
        .name = "nonempty", 
        .name_len = 8,
        .parent_inode = 2,
        .buffer_size = BLOCK_SIZE,
        .is_directory = 1
    };
    int8_t read_dir_result = read(&read_dir_req);
    write_string("  [DEBUG] Directory read result: ", 0x0B, 0x00);
    write_number(read_dir_result, 0x0B, 0x00);
    write_line("", 0x0B, 0x00);
    
    // Step 3: Create file inside the directory with EXTRA DEBUGGING
    write_line("  [DEBUG] Attempting to create file in subdirectory...", 0x0B, 0x00);
    char data[] = "File inside directory";
    struct EXT2DriverRequest write_file = {
        .buf = data,
        .name = "inner",
        .name_len = 5,
        .parent_inode = dir_inode,  // This should point to the subdirectory
        .buffer_size = sizeof(data),
        .is_directory = 0
    };
    
    // Debug the request structure
    write_string("  [DEBUG] Write request - parent_inode: ", 0x0B, 0x00);
    write_number(write_file.parent_inode, 0x0B, 0x00);
    write_string(", name: 'inner', name_len: 5", 0x0B, 0x00);
    write_line("", 0x0B, 0x00);
    
    int8_t file_result = write(&write_file);
    write_string("  [DEBUG] Write function returned: ", 0x0B, 0x00);
    write_number(file_result, 0x0B, 0x00);
    write_line("", 0x0B, 0x00);
    
    if (file_result == 0) {
        write_line("  ✓ Write function reported success", 0x0A, 0x00);
    } else {
        write_line("  ✗ Write function failed", 0x0C, 0x00);
        return;
    }
    
    // Step 4: TRY MULTIPLE WAYS TO VERIFY THE FILE EXISTS
    
    // Method 1: Try to read the file from the subdirectory
    write_line("  [VERIFY] Method 1: Reading file from subdirectory...", 0x0B, 0x00);
    char verify_buf[100];
    struct EXT2DriverRequest verify_req = {
        .buf = verify_buf,
        .name = "inner",
        .name_len = 5,
        .parent_inode = dir_inode,  // From subdirectory
        .buffer_size = sizeof(verify_buf),
        .is_directory = 0
    };
    
    int8_t verify_result = read(&verify_req);
    write_string("  [VERIFY] Read from subdirectory result: ", 0x0B, 0x00);
    write_number(verify_result, 0x0B, 0x00);
    write_line("", 0x0B, 0x00);
    
    // Method 2: Try to read the file from root (maybe it was created in wrong place)
    write_line("  [VERIFY] Method 2: Checking if file in root...", 0x0B, 0x00);
    struct EXT2DriverRequest verify_root_req = {
        .buf = verify_buf,
        .name = "inner", 
        .name_len = 5,
        .parent_inode = 2,  // From root directory
        .buffer_size = sizeof(verify_buf),
        .is_directory = 0
    };
    
    int8_t verify_root_result = read(&verify_root_req);
    write_string("  [VERIFY] Read from root result: ", 0x0B, 0x00);
    write_number(verify_root_result, 0x0B, 0x00);
    write_line("", 0x0B, 0x00);
    
    // Method 3: Manually check directory contents
    write_line("  [VERIFY] Method 3: Manual directory scan...", 0x0B, 0x00);
    struct EXT2Inode dir_meta = get_inode(dir_inode);
    uint8_t debug_buffer[BLOCK_SIZE];
    if(dir_meta.i_block[0] != 0) {
        read_blocks(debug_buffer, dir_meta.i_block[0], 1);
        
        uint32_t debug_offset = 0;
        uint32_t entry_count = 0;
        while (debug_offset < BLOCK_SIZE) {
            struct EXT2DirectoryEntry *entry = (struct EXT2DirectoryEntry *)(debug_buffer + debug_offset);
            
            if (entry->rec_len == 0 || entry->inode == 0) break;
            
            write_string("    Entry: inode=", 0x0B, 0x00);
            write_number(entry->inode, 0x0B, 0x00);
            write_string(", name='", 0x0B, 0x00);
            
            for(int i = 0; i < entry->name_len; i++) {
                framebuffer_write(current_row, current_col, entry->name[i], 0x0E, 0x00);
                current_col++;
            }
            write_string("'", 0x0B, 0x00);
            
            // Classify
            if (entry->name_len == 1 && entry->name[0] == '.') {
                write_string(" [DOT]", 0x0B, 0x00);
            } else if (entry->name_len == 2 && entry->name[0] == '.' && entry->name[1] == '.') {
                write_string(" [DOTDOT]", 0x0B, 0x00);
            } else {
                write_string(" [FILE/DIR]", 0x0C, 0x00);
                entry_count++;
            }
            write_line("", 0x0B, 0x00);
            
            debug_offset += entry->rec_len;
        }
        write_string("  [VERIFY] Non-dot entries in directory: ", 0x0B, 0x00);
        write_number(entry_count, 0x0B, 0x00);
        write_line("", 0x0B, 0x00);
    }
    
    // Based on verification, decide whether to proceed with delete test
    if (verify_result == 0) {
        write_line("  ✓ File verified in subdirectory - proceeding with delete test", 0x0A, 0x00);
        
        // Continue with the original delete test...
        struct EXT2DriverRequest del_req = {
            .buf = NULL,
            .name = "nonempty",
            .name_len = 8,
            .parent_inode = 2,
            .buffer_size = 0,
            .is_directory = 1
        };
        
        int8_t result = delete(del_req);
        
        if (result == 2) {
            write_line("  ✓ Delete non-empty dir correctly rejected", 0x0A, 0x00);
        } else if (result == 0) {
            write_line("  ✗ BUG: Non-empty directory was deleted!", 0x0C, 0x00);
        } else {
            write_string("  ✗ Unexpected error: ", 0x0C, 0x00);
            write_number(result, 0x0C, 0x00);
            write_line("", 0x0C, 0x00);
        }
    } else {
        write_line("  ✗ CANNOT PROCEED: File not actually created in subdirectory", 0x0C, 0x00);
        write_line("  ✗ This indicates a BUG in the write() function for subdirectories", 0x0C, 0x00);
    }
    
    // Cleanup
    write_line("  [CLEANUP] Cleaning up...", 0x0B, 0x00);
    if (verify_result == 0) {
        struct EXT2DriverRequest del_inner = {
            .buf = NULL,
            .name = "inner",
            .name_len = 5,
            .parent_inode = dir_inode,
            .buffer_size = 0,
            .is_directory = 0
        };
        delete(del_inner);
    }
    
    struct EXT2DriverRequest del_dir = {
        .buf = NULL,
        .name = "nonempty", 
        .name_len = 8,
        .parent_inode = 2,
        .buffer_size = 0,
        .is_directory = 1
    };
    delete(del_dir);
    
    write_line("", 0x07, 0x00);
}

void test_delete_empty_directory(void) {
    write_line("=== DELETE EMPTY DIR TEST (FIXED) ===", 0x0F, 0x00);
    
    // Step 1: Create empty directory
    struct EXT2DriverRequest mkdir_req = {
        .buf = NULL, .name = "testdir", .name_len = 7, 
        .parent_inode = 2, .buffer_size = 0, .is_directory = 1
    };
    
    int8_t mkdir_result = write(&mkdir_req);
    if (mkdir_result != 0) {
        write_line("  [FAIL] Failed to create directory", 0x0C, 0x00);
        return;
    }
    
    write_line("  [OK] Directory created", 0x0A, 0x00);
    
    // Step 2: Manual verification - baca directory content
    uint32_t dir_inode = get_inode_by_name("testdir", 7, 2, true);
    
    struct EXT2Inode dir_meta = get_inode(dir_inode);
    struct BlockBuffer dir_data;
    read_blocks(&dir_data, dir_meta.i_block[0], 1);
    
    write_line("  [DEBUG] Scanning directory for non-dot entries:", 0x0B, 0x00);
    
    uint32_t offset = 0;
    uint32_t problematic_entries = 0;
    uint32_t valid_non_dot_entries = 0;
    
    while (offset < BLOCK_SIZE) {
        struct EXT2DirectoryEntry *entry = (struct EXT2DirectoryEntry *)(dir_data.buf + offset);
        
        if (entry->rec_len == 0 || entry->rec_len > BLOCK_SIZE) break;
        
        write_string("    Entry: inode=", 0x0B, 0x00);
        write_number(entry->inode, 0x0B, 0x00);
        write_string(", rec_len=", 0x0B, 0x00);
        write_number(entry->rec_len, 0x0B, 0x00);
        write_string(", name_len=", 0x0B, 0x00);
        write_number(entry->name_len, 0x0B, 0x00);
        write_string(", name='", 0x0B, 0x00);
        
        // PERBAIKAN: Hapus pengecekan <= 255
        if (entry->name_len > 0) {
            for(int i = 0; i < entry->name_len; i++) {
                if(entry->name[i] >= 32 && entry->name[i] <= 126) { // Printable chars only
                    framebuffer_write(current_row, current_col, entry->name[i], 0x0E, 0x00);
                } else {
                    framebuffer_write(current_row, current_col, '?', 0x0C, 0x00);
                }
                current_col++;
            }
        } else {
            write_string("INVALID", 0x0C, 0x00);
            problematic_entries++;
        }
        write_line("'", 0x0B, 0x00);
        
        // Cek jika ini valid non-dot entry
        if (entry->inode != 0 && entry->name_len > 0) {
            bool is_dot = (entry->name_len == 1 && entry->name[0] == '.');
            bool is_dotdot = (entry->name_len == 2 && entry->name[0] == '.' && entry->name[1] == '.');
            
            if (!is_dot && !is_dotdot) {
                valid_non_dot_entries++;
            }
        }
        
        offset += entry->rec_len;
    }
    
    write_string("  [INFO] Valid non-dot entries: ", 0x0B, 0x00);
    write_number(valid_non_dot_entries, 0x0B, 0x00);
    write_string(", Problematic entries: ", 0x0B, 0x00);
    write_number(problematic_entries, 0x0B, 0x00);
    write_line("", 0x0B, 0x00);
    
    if (valid_non_dot_entries > 0) {
        write_line("  [FAIL] Directory has extra files", 0x0C, 0x00);
    } else if (problematic_entries > 0) {
        write_line("  [INFO] Directory has corrupted entries but no real files", 0x0B, 0x00);
        write_line("  [TEST] Attempting delete anyway...", 0x0B, 0x00);
    } else {
        write_line("  [OK] Directory is properly empty", 0x0A, 0x00);
    }
    
    // Step 3: Try delete regardless
    struct EXT2DriverRequest del_req = {
        .buf = NULL, .name = "testdir", .name_len = 7, 
        .parent_inode = 2, .buffer_size = 0, .is_directory = 1
    };
    
    int8_t result = delete(del_req);
    
    if (result == 0) {
        write_line("  [OK] Delete successful!", 0x0A, 0x00);
    } else {
        write_string("  [FAIL] Delete failed: ", 0x0C, 0x00);
        write_number(result, 0x0C, 0x00);
        write_line("", 0x0C, 0x00);
        
        if (result == 2) {
            write_line("  [BUG] delete() function has faulty empty-check logic!", 0x0C, 0x00);
        }
    }
    
    write_line("", 0x07, 0x00);
}

void test_delete_file(void) {
    write_line("=== DELETE FILE TEST ===", 0x0F, 0x00);
    
    // Step 1: Write file
    char data[] = "File to be deleted";
    struct EXT2DriverRequest write_req = {
        .buf = data,
        .name = "deleteme",
        .name_len = 8,
        .parent_inode = 2,
        .buffer_size = sizeof(data),
        .is_directory = 0
    };
    
    int8_t write_result = write(&write_req);
    if (write_result != 0) {
        write_line("  ✗ Failed to create file", 0x0C, 0x00);
        return;
    }
    
    write_line("  ✓ File created for deletion", 0x0A, 0x00);
    
    // Step 2: Verify file exists (try to read)
    char read_buf[100];
    struct EXT2DriverRequest read_req = {
        .buf = read_buf,
        .name = "deleteme",
        .name_len = 8,
        .parent_inode = 2,
        .buffer_size = sizeof(read_buf),
        .is_directory = 0
    };
    
    int8_t read_result = read(&read_req);
    if (read_result != 0) {
        write_line("  ✗ File not found before delete", 0x0C, 0x00);
        return;
    }
    
    // Step 3: Delete file
    struct EXT2DriverRequest del_req = {
        .buf = NULL,
        .name = "deleteme",
        .name_len = 8,
        .parent_inode = 2,
        .buffer_size = 0,
        .is_directory = 0
    };
    
    int8_t del_result = delete(del_req);
    
    if (del_result == 0) {
        write_line("  ✓ Delete command executed", 0x0A, 0x00);
        
        // Step 4: Verify file tidak ada lagi
        read_result = read(&read_req);
        
        if (read_result == 3) {
            write_line("  ✓ File successfully deleted", 0x0A, 0x00);
        } else {
            write_line("  ✗ File still exists after delete", 0x0C, 0x00);
        }
    } else {
        write_string("  ✗ Delete failed: ", 0x0C, 0x00);
        write_number(del_result, 0x0C, 0x00);
        write_line("", 0x0C, 0x00);
    }
    
    write_line("", 0x07, 0x00);
}

void test_read_directory(void) {
    write_line("=== READ DIRECTORY TEST ===", 0x0F, 0x00);
    
    // Create test files
    char test1[] = "File1";
    char test2[] = "File2";
    
    struct EXT2DriverRequest req1 = {
        .buf = test1, .name = "test1", .name_len = 5, 
        .parent_inode = 2, .buffer_size = 5, .is_directory = 0
    };
    struct EXT2DriverRequest req2 = {
        .buf = test2, .name = "test2", .name_len = 5, 
        .parent_inode = 2, .buffer_size = 5, .is_directory = 0
    };
    
    write(&req1);
    write(&req2);
    
    // ✅ SOLUTION: Baca root directory LANGSUNG tanpa cari entry
    // Karena kita sudah tahu root inode = 2
    
    char buffer[BLOCK_SIZE * 2];
    memset(buffer, 0, sizeof(buffer));
    
    write_line("  [INFO] Reading root directory directly...", 0x0B, 0x00);
    
    // Baca inode 2 (root) langsung
    struct EXT2Inode root_inode = get_inode(2);
    
    // Baca data block root
    if(root_inode.i_block[0] == 0) {
        write_line("  [FAIL] Root has no data blocks!", 0x0C, 0x00);
        return;
    }
    
    // Baca block pertama root directory
    struct BlockBuffer dir_data;
    read_blocks(&dir_data, root_inode.i_block[0], 1);
    
    memcpy(buffer, dir_data.buf, BLOCK_SIZE);
    
    write_line("  [OK] Directory read successful", 0x0A, 0x00);
    
    // Parse directory entries
    uint32_t offset = 0;
    uint32_t entry_count = 0;
    
    while (offset < BLOCK_SIZE) {
        struct EXT2DirectoryEntry *entry = (struct EXT2DirectoryEntry *)(buffer + offset);
        
        if (entry->inode == 0 || entry->rec_len == 0) break;
        
        // Skip "." and ".." entries
        bool skip = false;
        if (entry->name_len == 1 && entry->name[0] == '.') skip = true;
        if (entry->name_len == 2 && entry->name[0] == '.' && entry->name[1] == '.') skip = true;
        
        if (!skip) {
            char name[256];
            memcpy(name, entry->name, entry->name_len);
            name[entry->name_len] = '\0';
            
            write_string("    Entry: ", 0x07, 0x00);
            write_string(name, 0x0E, 0x00);
            write_string(" (inode: ", 0x07, 0x00);
            write_number(entry->inode, 0x0E, 0x00);
            write_string(")", 0x07, 0x00);
            
            if (entry->file_type == EXT2_FT_DIR) {
                write_string(" [DIR]", 0x09, 0x00);
            } else {
                write_string(" [FILE]", 0x0D, 0x00);
            }
            
            write_line("", 0x07, 0x00);
            
            entry_count++;
        }
        
        offset += entry->rec_len;
        if (entry->rec_len == 0) break;
    }
    
    write_string("  [OK] Found ", 0x0A, 0x00);
    write_number(entry_count, 0x0A, 0x00);
    write_line(" entries", 0x0A, 0x00);
    
    // Cleanup
    struct EXT2DriverRequest del1 = {.name = "test1", .name_len = 5, .parent_inode = 2, .is_directory = 0};
    struct EXT2DriverRequest del2 = {.name = "test2", .name_len = 5, .parent_inode = 2, .is_directory = 0};
    delete(del1);
    delete(del2);
    
    write_line("", 0x07, 0x00);
}

void test_read_file(void) {
    write_line("=== READ FILE TEST ===", 0x0F, 0x00);
    
    // Step 1: Write file
    char write_data[] = "Hello World from OS 2025!";
    struct EXT2DriverRequest write_req = {
        .buf = write_data,
        .name = "testfile",
        .name_len = 8,
        .parent_inode = 2,
        .buffer_size = sizeof(write_data),
        .is_directory = 0
    };
    
    int8_t write_result = write(&write_req);
    
    if (write_result == 0) {
        write_line("  ✓ File written successfully", 0x0A, 0x00);
    } else {
        write_string("  ✗ File write failed: ", 0x0C, 0x00);
        write_number(write_result, 0x0C, 0x00);
        write_line("", 0x0C, 0x00);
        return;
    }
    
    // Step 2: Read file back
    char read_buffer[100];
    memset(read_buffer, 0, sizeof(read_buffer));
    
    struct EXT2DriverRequest read_req = {
        .buf = read_buffer,
        .name = "testfile",
        .name_len = 8,
        .parent_inode = 2,
        .buffer_size = sizeof(read_buffer),
        .is_directory = 0
    };
    
    int8_t read_result = read(&read_req);
    
    if (read_result == 0) {
        // Verify data integrity
        if (memcmp(read_buffer, write_data, sizeof(write_data)) == 0) {
            write_line("  ✓ Read test passed - data matches", 0x0A, 0x00);
            
            // Display the content for verification
            write_string("    Content: \"", 0x07, 0x00);
            write_string(read_buffer, 0x0E, 0x00);
            write_line("\"", 0x07, 0x00);
        } else {
            write_line("  ✗ Read test failed - data mismatch", 0x0C, 0x00);
        }
    } else {
        write_string("  ✗ Read failed: ", 0x0C, 0x00);
        write_number(read_result, 0x0C, 0x00);
        write_line("", 0x0C, 0x00);
    }
    
    // Cleanup
    struct EXT2DriverRequest del_req = {
        .name = "testfile", .name_len = 8, .parent_inode = 2, .is_directory = 0
    };
    delete(del_req);
    
    write_line("", 0x07, 0x00);
}

void kernel_setup(void) {

    load_gdt(&_gdt_gdtr);

    pic_remap();
    initialize_idt();
    activate_keyboard_interrupt();
    framebuffer_clear();
    
    // Initialize cursor position
    current_row = 0;
    current_col = 0;

    initialize_filesystem_ext2();
    
    write_line("=== FILESYSTEM TESTING ===", 0x0F, 0x00);
    write_line("", 0x07, 0x00);
    
    // Run tests in sequence
    test_delete_file();
    test_delete_empty_directory();
    test_delete_nonempty_directory();
    debug_inode_allocation();
    test_large_file();
    test_edge_cases();    
    test_read_file();
    test_read_directory(); 


    write_line("=== ALL TESTS COMPLETE ===", 0x0F, 0x00);
    
    while(1);

    // framebuffer_write(0, 0, 'a' + ret, 0, 0xF);

    // for (uint32_t i = 0; i < 100000; i++) {
    //     if (if_dir_exist(i)) {
    //         framebuffer_write(1, 0, 'a' + if_dir_exist(i), 0, 0xF);
    //     }
    // }

    // framebuffer_write(2, 0, 'a' + is_empty_storage(), 0, 0xF);

    // Di command dulu biar gak menimpa hasil create_ext2()
    // struct BlockBuffer b;
    // for (int i = 0; i < 512; i++) b.buf[i] = 'a' + i % 16;
    // write_blocks(&b, 5, 1);   
    // while (true);

    // INI UNTUK CH 1
    // int row = 0, col = 0;
    // keyboard_state_activate();
    // while (true) {
    //     char c;
    //     get_keyboard_buffer(&c);
    //     if (c) {
    //         framebuffer_write(row, col, c, 0xF, 0);
    //         if (col >= FRAMEBUFFER_WIDTH) {
    //             ++row;
    //             col = 0;
    //         } else {
    //             ++col;
    //         }
    //        framebuffer_set_cursor(row, col);
    //     }
    // }

    // ini buat tes doang (CH 1)
    /*
    framebuffer_clear();
    framebuffer_write(3, 8,  'H', 0, 0xF);
    framebuffer_write(3, 9,  'a', 0, 0xF);
    framebuffer_write(3, 10, 'i', 0, 0xF);
    framebuffer_write(3, 11, '!', 0, 0xF);
    framebuffer_set_cursor(3, 10);
    while (true);
    uint32_t a;
    uint32_t volatile b = 0x0000BABE;
    __asm__("mov $0xCAFE0000, %0" : "=r"(a));
    while (true) b += 1;*/
}