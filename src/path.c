#include "header/path/path.h"
#include "header/filesystem/ext2.h"
#include "header/stdlib/string.h"
#include <stdint.h>

// Global PATH environment
PathEnvironment global_path_env;

// Static buffer untuk resolved path
static char resolved_path_buffer[MAX_PATH_LENGTH * 2];

// Helper: check if file exists in directory
static bool file_exists_in_dir(uint32_t dir_inode, const char *filename) {
    struct BlockBuffer dir_buf[16];
    struct EXT2DriverRequest req = {
        .buf = dir_buf,
        .name = "",
        .name_len = 0,
        .parent_inode = dir_inode,
        .buffer_size = BLOCK_SIZE * 16,
        .is_directory = true
    };
    
    int8_t rc;
    read_directory(&req);
    
    uint8_t *ptr = (uint8_t*)dir_buf;
    uint32_t offset = 0;
    
    while (offset + 8 <= BLOCK_SIZE * 16) {
        struct EXT2DirectoryEntry *e = (struct EXT2DirectoryEntry*)(ptr + offset);
        if (e->rec_len < 8) break;
        
        if (e->inode != 0 && e->name_len > 0) {
            char name[256];
            for (uint8_t i = 0; i < e->name_len; i++) name[i] = e->name[i];
            name[e->name_len] = '\0';
            
            if (strcmp(name, filename) == 0 && e->file_type == EXT2_FT_REG_FILE) {
                return true;
            }
        }
        offset += e->rec_len;
    }
    return false;
}

// Helper: resolve directory path to inode (simplified, only handles /bin, /usr/bin style)
static uint32_t resolve_dir_to_inode(const char *path) {
    // For now, we'll use a simple mapping
    // You can extend this to actually traverse the filesystem
    
    if (strcmp(path, "/bin") == 0) {
        // Assume /bin has inode 4 (adjust based on your filesystem)
        return 4;
    }
    else if (strcmp(path, "/usr/bin") == 0) {
        // Assume /usr/bin has inode 5 (adjust based on your filesystem)
        return 5;
    }
    else if (strcmp(path, "/sbin") == 0) {
        return 6;
    }
    
    // If path doesn't match, try to resolve dynamically
    // This is a simplified version - you'd need full path traversal
    return 0;
}

// Inisialisasi PATH dengan default directories
void path_init(void) {
    global_path_env.count = 0;
    
    // Try to load from disk
    path_load_from_disk();
    
    // If no config found, set defaults
    if (global_path_env.count == 0) {
        path_add("/bin");
        path_add("/usr/bin");
        path_save_to_disk();
    }
}

// Load PATH configuration from disk
void path_load_from_disk(void) {
    // Read from a special file, e.g., /etc/pathconfig
    // For simplicity, we'll store it in a known inode (adjust as needed)
    
    struct BlockBuffer buf[16];
    struct EXT2DriverRequest req = {
        .buf = buf,
        .name = "pathcfg",  // shortened name
        .name_len = 7,
        .parent_inode = 2,  // Assume stored in root for now
        .buffer_size = BLOCK_SIZE * 16,
        .is_directory = false
    };
    
    int8_t rc = read(&req);
    
    if (rc == 0) {
        // Parse the file content
        char *data = (char*)buf;
        uint32_t offset = 0;
        global_path_env.count = 0;
        
        char line[MAX_PATH_LENGTH];
        int line_pos = 0;
        
        while (offset < BLOCK_SIZE * 16 && global_path_env.count < MAX_PATH_ENTRIES) {
            char c = data[offset++];
            
            if (c == '\n' || c == '\0') {
                if (line_pos > 0) {
                    line[line_pos] = '\0';
                    strcpy(global_path_env.paths[global_path_env.count], line);
                    global_path_env.count++;
                    line_pos = 0;
                }
                if (c == '\0') break;
            } else if (line_pos < MAX_PATH_LENGTH - 1) {
                line[line_pos++] = c;
            }
        }
    } else {
        global_path_env.count = 0;
    }
}

// Save PATH configuration to disk
void path_save_to_disk(void) {
    // Prepare data to write
    char buf[BLOCK_SIZE * 16];
    uint32_t pos = 0;
    
    for (uint32_t i = 0; i < global_path_env.count; i++) {
        uint32_t len = strlenCustom(global_path_env.paths[i]);
        for (uint32_t j = 0; j < len && pos < sizeof(buf) - 2; j++) {
            buf[pos++] = global_path_env.paths[i][j];
        }
        if (pos < sizeof(buf) - 1) {
            buf[pos++] = '\n';
        }
    }
    buf[pos] = '\0';
    
    // Try to delete old config if exists
    struct EXT2DriverRequest del_req = {
        .buf = NULL,
        .name = "pathcfg",
        .name_len = 7,
        .parent_inode = 2,
        .buffer_size = 0,
        .is_directory = false
    };
    delete(del_req);  // Ignore error if doesn't exist
    
    // Write new config
    struct EXT2DriverRequest write_req = {
        .buf = buf,
        .name = "pathcfg",
        .name_len = 7,
        .parent_inode = 2,
        .buffer_size = pos,
        .is_directory = false
    };
    
    write(&write_req);
}

// Add directory to PATH
int8_t path_add(const char *directory) {
    if (global_path_env.count >= MAX_PATH_ENTRIES) {
        return -1;  // PATH is full
    }
    
    // Check for duplicates
    for (uint32_t i = 0; i < global_path_env.count; i++) {
        if (strcmp(global_path_env.paths[i], directory) == 0) {
            return 0;  // Already exists, not an error
        }
    }
    
    // Add directory
    strcpy(global_path_env.paths[global_path_env.count], directory);
    global_path_env.count++;
    
    // Save to disk
    path_save_to_disk();
    
    return 0;
}

// Remove directory from PATH
int8_t path_remove(const char *directory) {
    int32_t found = -1;
    
    // Find the directory
    for (uint32_t i = 0; i < global_path_env.count; i++) {
        if (strcmp(global_path_env.paths[i], directory) == 0) {
            found = i;
            break;
        }
    }
    
    if (found == -1) {
        return -1;  // Not found
    }
    
    // Shift all elements after it
    for (uint32_t i = found; i < global_path_env.count - 1; i++) {
        strcpy(global_path_env.paths[i], global_path_env.paths[i + 1]);
    }
    
    global_path_env.count--;
    
    // Save to disk
    path_save_to_disk();
    
    return 0;
}

// Print all directories in PATH
void path_print(void) {
    // This function is meant to be called from user-shell
    // We'll provide the data, shell handles printing
}

// Resolve command to full path
char* path_resolve(const char *command, uint32_t cwd_inode) {
    // If command is already a path (contains '/'), return as-is
    if (command[0] == '/' || strstr(command, "./") == command) {
        return (char*)command;
    }
    
    if (file_exists_in_dir(cwd_inode, command)) {
        strcpy(resolved_path_buffer, "./");
        strcat(resolved_path_buffer, command);
        return resolved_path_buffer;
    }
    
    for (uint32_t i = 0; i < global_path_env.count; i++) {
        uint32_t dir_inode = resolve_dir_to_inode(global_path_env.paths[i]);
        
        if (dir_inode == 0) continue;
        
        if (file_exists_in_dir(dir_inode, command)) {
            strcpy(resolved_path_buffer, global_path_env.paths[i]);
            strcat(resolved_path_buffer, "/");
            strcat(resolved_path_buffer, command);
            return resolved_path_buffer;
        }
    }
    
    return NULL;
}