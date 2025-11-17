#include <stdint.h>
#include "header/filesystem/ext2.h"
#include "header/stdlib/stdtype.h"
#include "header/stdlib/string.h"

// Shell constants
#define MAX_INPUT_LENGTH 256
#define MAX_TOKENS 32
#define MAX_COMMANDS 16
#define OUTPUT_BUFFER_SIZE 8192
#define MAX_PATH_LENGTH 256
#define BLOCK_COUNT 16

// Syscall wrapper
void syscall(uint32_t eax, uint32_t ebx, uint32_t ecx, uint32_t edx) {
    __asm__ volatile("mov %0, %%ebx" : : "r"(ebx));
    __asm__ volatile("mov %0, %%ecx" : : "r"(ecx));
    __asm__ volatile("mov %0, %%edx" : : "r"(edx));
    __asm__ volatile("mov %0, %%eax" : : "r"(eax));
    __asm__ volatile("int $0x30");
}

// Helper syscalls
void sys_read(struct EXT2DriverRequest *request, int32_t *retcode) {
    syscall(0, (uint32_t)request, (uint32_t)retcode, 0);
}

void sys_read_dir(struct EXT2DriverRequest *request, int32_t *retcode) {
    syscall(1, (uint32_t)request, (uint32_t)retcode, 0);
}

void sys_write(struct EXT2DriverRequest *request, int32_t *retcode) {
    syscall(2, (uint32_t)request, (uint32_t)retcode, 0);  // BENAR!
}

void sys_delete(struct EXT2DriverRequest *request, int32_t *retcode) {
    syscall(3, (uint32_t)request, (uint32_t)retcode, 0);  // BENAR!
}

void sys_get_keyboard(char *buf) {
    syscall(4, (uint32_t)buf, 0, 0);
}

void sys_putchar(char c, uint32_t color) {
    syscall(5, (uint32_t)c, color, 0);
}

void sys_puts(char *str, uint32_t len, uint32_t color) {
    syscall(6, (uint32_t)str, len, color);
}

void sys_activate_keyboard() {
    syscall(7, 0, 0, 0);
}

void sys_move_cursor(uint32_t row, uint32_t col) {
    syscall(8, row, col, 0);
}

void sys_clear_screen() {
    syscall(9, 0, 0, 0);
}

// String utility functions
int strlen(const char *str) {
    int len = 0;
    while (str[len] != '\0') len++;
    return len;
}

int strcmp(const char *s1, const char *s2) {
    while (*s1 && (*s1 == *s2)) {
        s1++;
        s2++;
    }
    return *(unsigned char *)s1 - *(unsigned char *)s2;
}

int strncmp(const char *s1, const char *s2, int n) {
    while (n && *s1 && (*s1 == *s2)) {
        s1++;
        s2++;
        n--;
    }
    return n == 0 ? 0 : *(unsigned char *)s1 - *(unsigned char *)s2;
}

void strcpy(char *dst, const char *src) {
    while (*src) {
        *dst++ = *src++;
    }
    *dst = '\0';
}

void strncpy(char *dst, const char *src, int n) {
    int i;
    for (i = 0; i < n && src[i] != '\0'; i++) {
        dst[i] = src[i];
    }
    for (; i < n; i++) {
        dst[i] = '\0';
    }
}

void strcat(char *dst, const char *src) {
    while (*dst) dst++;
    while (*src) *dst++ = *src++;
    *dst = '\0';
}

char *strstr(const char *haystack, const char *needle) {
    if (!*needle) return (char *)haystack;
    
    for (; *haystack; haystack++) {
        const char *h = haystack;
        const char *n = needle;
        
        while (*h && *n && (*h == *n)) {
            h++;
            n++;
        }
        
        if (!*n) return (char *)haystack;
    }
    return NULL;
}

// Shell state
static char cwd_path[MAX_PATH_LENGTH] = "/";
static uint32_t cwd_inode = 2; // Root inode
static char input_buffer[MAX_INPUT_LENGTH];
static char output_buffer[OUTPUT_BUFFER_SIZE];
static int output_pos = 0;

// Token structure for parsing
struct Token {
    char data[64];
    int length;
};

// Command structure for pipeline
struct Command {
    char *args[MAX_TOKENS];
    int argc;
};

// Output buffer functions
void buffer_clear() {
    output_pos = 0;
    memset(output_buffer, 0, OUTPUT_BUFFER_SIZE);
}

void buffer_putchar(char c) {
    if (output_pos < OUTPUT_BUFFER_SIZE - 1) {
        output_buffer[output_pos++] = c;
    }
}

void buffer_puts(const char *str) {
    while (*str && output_pos < OUTPUT_BUFFER_SIZE - 1) {
        output_buffer[output_pos++] = *str++;
    }
}

void buffer_flush() {
    if (output_pos > 0) {
        sys_puts(output_buffer, output_pos, 0x0F);
        buffer_clear();
    }
}

void print_prompt() {
    sys_puts(cwd_path, strlen(cwd_path), 0x0B);
    sys_puts(" $ ", 3, 0x0F);
}

// Read line from keyboard
void read_line(char *buffer, int max_len) {
    int pos = 0;
    char c;
    while (1) {
        sys_get_keyboard(&c);
        if (c == '\n') {
            buffer[pos] = '\0';
            sys_putchar('\n', 0x0F);
            break;
        } else if (c == '\b') {
            if (pos > 0) {
                pos--;
                sys_putchar('\b', 0x0F);
            }
        } else if (c >= 32 && c <= 126 && pos < max_len - 1) {
            buffer[pos++] = c;
            sys_putchar(c, 0x0F);
        }
    }
}

// Tokenize input
int tokenize(char *input, struct Token *tokens, int max_tokens) {
    int count = 0;
    int i = 0;
    int token_pos = 0;
    
    while (input[i] != '\0' && count < max_tokens) {
        // Skip whitespace
        while (input[i] == ' ' || input[i] == '\t') i++;
        
        if (input[i] == '\0') break;
        
        token_pos = 0;
        while (input[i] != '\0' && input[i] != ' ' && input[i] != '\t' && input[i] != '|') {
            if (token_pos < 63) {
                tokens[count].data[token_pos++] = input[i];
            }
            i++;
        }
        
        tokens[count].data[token_pos] = '\0';
        tokens[count].length = token_pos;
        count++;
        
        // Check for pipe
        if (input[i] == '|') {
            strcpy(tokens[count].data, "|");
            tokens[count].length = 1;
            count++;
            i++;
        }
    }
    
    return count;
}

// Parse commands separated by pipes
int parse_pipeline(struct Token *tokens, int token_count, struct Command *commands) {
    int cmd_count = 0;
    int arg_idx = 0;
    
    commands[cmd_count].argc = 0;
    
    for (int i = 0; i < token_count; i++) {
        if (strcmp(tokens[i].data, "|") == 0) {
            commands[cmd_count].args[commands[cmd_count].argc] = NULL;
            cmd_count++;
            commands[cmd_count].argc = 0;
            arg_idx = 0;
        } else {
            commands[cmd_count].args[arg_idx++] = tokens[i].data;
            commands[cmd_count].argc++;
        }
    }
    
    commands[cmd_count].args[commands[cmd_count].argc] = NULL;
    return cmd_count + 1;
}

// Built-in command: cd
void cmd_cd(struct Command *cmd) {
    if (cmd->argc < 2) {
        buffer_puts("cd: missing operand\n");
        return;
    }
    
    char *target = cmd->args[1];
    
    // Handle ".."
    if (strcmp(target, "..") == 0) {
        if (cwd_inode == 2) {
            return;
        }
        
        struct BlockBuffer bl[BLOCK_COUNT];
        struct EXT2DriverRequest request = {
            .buf = bl,
            .parent_inode = cwd_inode,
            .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
        };
        
        int32_t retcode;
        sys_read_dir(&request, &retcode);
        
        if (retcode == 0) {
            // JANGAN PRINT BUFFER DI SINI!
            // Cari entry ".." menggunakan offset iteration
            uint8_t *buf_ptr = (uint8_t *)bl;
            uint32_t offset = 0;
            
            while (offset < BLOCK_SIZE * BLOCK_COUNT) {
                struct EXT2DirectoryEntry *entry = (struct EXT2DirectoryEntry *)(buf_ptr + offset);
                
                if (entry->rec_len == 0) break;
                
                if (entry->inode != 0 && entry->name_len == 2 && 
                    entry->name[0] == '.' && entry->name[1] == '.') {
                    cwd_inode = entry->inode;
                    
                    // Update path
                    if (strcmp(cwd_path, "/") != 0) {
                        int len = strlen(cwd_path);
                        for (int j = len - 2; j >= 0; j--) {
                            if (cwd_path[j] == '/') {
                                cwd_path[j + 1] = '\0';
                                break;
                            }
                        }
                        if (strlen(cwd_path) == 0) {
                            strcpy(cwd_path, "/");
                        }
                    }
                    break;
                }
                
                offset += entry->rec_len;
            }
        }
        return;
    }
    
    // Handle absolute path
    if (target[0] == '/') {
        cwd_inode = 2;
        strcpy(cwd_path, "/");
        target++;
        if (*target == '\0') return;
    }
    
    // Navigate to target directory
    struct BlockBuffer bl[BLOCK_COUNT];
    struct EXT2DriverRequest request = {
        .buf = bl,
        .parent_inode = cwd_inode,
        .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
    };
    
    int32_t retcode;
    sys_read_dir(&request, &retcode);
    
    if (retcode != 0) {
        buffer_puts("cd: cannot read directory\n");
        return;
    }
    
    // Find target using offset iteration
    uint8_t *buf_ptr = (uint8_t *)bl;
    uint32_t offset = 0;
    bool found = false;
    
    while (offset < BLOCK_SIZE * BLOCK_COUNT) {
        struct EXT2DirectoryEntry *entry = (struct EXT2DirectoryEntry *)(buf_ptr + offset);
        
        if (entry->rec_len == 0) break;
        
        if (entry->inode != 0) {
            // Compare name
            bool name_match = true;
            if (entry->name_len != strlen(target)) {
                name_match = false;
            } else {
                for (uint8_t i = 0; i < entry->name_len; i++) {
                    if (entry->name[i] != target[i]) {
                        name_match = false;
                        break;
                    }
                }
            }
            
            if (name_match) {
                if (entry->file_type == EXT2_FT_DIR) {
                    cwd_inode = entry->inode;
                    
                    // Update path
                    if (strcmp(cwd_path, "/") != 0) {
                        strcat(cwd_path, target);
                        strcat(cwd_path, "/");
                    } else {
                        strcpy(cwd_path, "/");
                        strcat(cwd_path, target);
                        strcat(cwd_path, "/");
                    }
                    
                    found = true;
                } else {
                    buffer_puts("cd: not a directory\n");
                    return;
                }
                break;
            }
        }
        
        offset += entry->rec_len;
    }
    
    if (!found) {
        buffer_puts("cd: no such directory\n");
    }
}
// Built-in command: ls
void cmd_ls(struct Command *cmd) {
    (void)cmd;
    struct BlockBuffer bl[BLOCK_COUNT];
    struct EXT2DriverRequest request = {
        .buf = bl,
        .parent_inode = cwd_inode,
        .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
    };
    
    int32_t retcode;
    sys_read_dir(&request, &retcode);
    
    buffer_puts("DEBUG: retcode = ");
    buffer_putchar('0' + retcode);
    buffer_puts("\n");
    
    if (retcode != 0) {
        buffer_puts("ls: cannot read directory\n");
        return;
    }
    
    // Print first 32 bytes as hex untuk debug
    buffer_puts("DEBUG: First 32 bytes:\n");
    uint8_t *buf_ptr = (uint8_t *)bl;
    for (int i = 0; i < 32; i++) {
        uint8_t b = buf_ptr[i];
        uint8_t high = (b >> 4) & 0xF;
        uint8_t low = b & 0xF;
        buffer_putchar(high < 10 ? '0' + high : 'A' + high - 10);
        buffer_putchar(low < 10 ? '0' + low : 'A' + low - 10);
        buffer_putchar(' ');
    }
    buffer_puts("\n");
    
    // Try offset iteration
    uint32_t offset = 0;
    int entry_count = 0;
    
    while (offset < BLOCK_SIZE * BLOCK_COUNT && entry_count < 10) {
        struct EXT2DirectoryEntry *entry = (struct EXT2DirectoryEntry *)(buf_ptr + offset);
        
        buffer_puts("Entry ");
        buffer_putchar('0' + entry_count);
        buffer_puts(": inode=");
        buffer_putchar('0' + ((entry->inode >> 4) & 0xF));
        buffer_putchar('0' + (entry->inode & 0xF));
        buffer_puts(" rec_len=");
        buffer_putchar('0' + entry->rec_len);
        buffer_puts(" name_len=");
        buffer_putchar('0' + entry->name_len);
        buffer_puts("\n");
        
        if (entry->rec_len == 0 || entry->rec_len > 512) {
            buffer_puts("Invalid rec_len, stopping\n");
            break;
        }
        
        offset += entry->rec_len;
        entry_count++;
    }
}
// Built-in command: mkdir
void cmd_mkdir(struct Command *cmd) {
    if (cmd->argc < 2) {
        buffer_puts("mkdir: missing operand\n");
        return;
    }
    
    struct BlockBuffer bl[BLOCK_COUNT];
    memset(bl, 0, sizeof(bl));  // Zero buffer
    
    struct EXT2DriverRequest request = {
        .buf = bl,
        .name = cmd->args[1],
        .parent_inode = cwd_inode,
        .buffer_size = 0,  // Directory = buffer_size 0
        .name_len = strlen(cmd->args[1]),
    };
    
    int32_t retcode;
    sys_write(&request, &retcode);
    
    // DEBUG: Print retcode
  if (retcode != 0) {
        buffer_puts("mkdir: cannot create directory (error ");
        buffer_putchar('0' + retcode);
        buffer_puts(")\n");
    }
}

// Built-in command: cat
void cmd_cat(struct Command *cmd) {
    if (cmd->argc < 2) {
        buffer_puts("cat: missing operand\n");
        return;
    }
    
    // Find file in current directory
    struct BlockBuffer dir_bl[BLOCK_COUNT];
    struct EXT2DriverRequest dir_req = {
        .buf = dir_bl,
        .parent_inode = cwd_inode,
        .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
    };
    
    int32_t retcode;
    sys_read_dir(&dir_req, &retcode);
    
    if (retcode != 0) {
        buffer_puts("cat: cannot read directory\n");
        return;
    }
    
    // Find file using offset iteration
    uint8_t *buf_ptr = (uint8_t *)dir_bl;
    uint32_t offset = 0;
    uint32_t file_inode = 0;
    
    while (offset < BLOCK_SIZE * BLOCK_COUNT) {
        struct EXT2DirectoryEntry *entry = (struct EXT2DirectoryEntry *)(buf_ptr + offset);
        
        if (entry->rec_len == 0 || entry->rec_len > BLOCK_SIZE) break;
        
        if (entry->inode != 0) {
            // Compare name
            bool name_match = (entry->name_len == strlen(cmd->args[1]));
            if (name_match) {
                for (uint8_t i = 0; i < entry->name_len; i++) {
                    if (entry->name[i] != cmd->args[1][i]) {
                        name_match = false;
                        break;
                    }
                }
            }
            
            if (name_match) {
                if (entry->file_type == EXT2_FT_REG_FILE) {
                    file_inode = entry->inode;
                    break;
                } else {
                    buffer_puts("cat: is a directory\n");
                    return;
                }
            }
        }
        
        offset += entry->rec_len;
    }
    
    if (file_inode == 0) {
        buffer_puts("cat: no such file\n");
        return;
    }
    
    // Read file content
    struct BlockBuffer file_bl[BLOCK_COUNT];
    struct EXT2DriverRequest file_req = {
        .buf = file_bl,
        .parent_inode = file_inode,
        .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
    };
    
    sys_read(&file_req, &retcode);
    
    if (retcode != 0) {
        buffer_puts("cat: cannot read file\n");
        return;
    }
    
    // Output file content
    for (uint32_t i = 0; i < BLOCK_SIZE * BLOCK_COUNT; i++) {
        char c = ((char *)file_bl)[i];
        if (c == '\0') break;
        buffer_putchar(c);
    }
    buffer_putchar('\n');
}

// Built-in command: cp
void cmd_cp(struct Command *cmd) {
    if (cmd->argc < 3) {
        buffer_puts("cp: missing operand\n");
        return;
    }
    
    // Find source file
    struct BlockBuffer dir_bl[BLOCK_COUNT];
    struct EXT2DriverRequest dir_req = {
        .buf = dir_bl,
        .parent_inode = cwd_inode,
        .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
    };
    
    int32_t retcode;
    sys_read_dir(&dir_req, &retcode);
    
    if (retcode != 0) {
        buffer_puts("cp: cannot read directory\n");
        return;
    }
    
    uint32_t src_inode = 0;
    for (uint32_t i = 0; i < BLOCK_COUNT * BLOCK_SIZE / sizeof(struct EXT2DirectoryEntry); i++) {
        struct EXT2DirectoryEntry *entry = (struct EXT2DirectoryEntry *)((char *)dir_bl + i * sizeof(struct EXT2DirectoryEntry));
        if (entry->inode != 0 && strcmp(entry->name, cmd->args[1]) == 0) {
            if (entry->file_type == EXT2_FT_REG_FILE) {
                src_inode = entry->inode;
                break;
            } else {
                buffer_puts("cp: source is a directory (not supported)\n");
                return;
            }
        }
    }
    
    if (src_inode == 0) {
        buffer_puts("cp: source file not found\n");
        return;
    }
    
    // Read source file
    struct BlockBuffer src_bl[BLOCK_COUNT];
    struct EXT2DriverRequest src_req = {
        .buf = src_bl,
        .parent_inode = src_inode,
        .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
    };
    
    sys_read(&src_req, &retcode);
    
    if (retcode != 0) {
        buffer_puts("cp: cannot read source file\n");
        return;
    }
    
    // Write to destination
    struct EXT2DriverRequest dst_req = {
        .buf = src_bl,
        .name = cmd->args[2],
        .parent_inode = cwd_inode,
        .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
        .name_len = strlen(cmd->args[2]),
    };
    
    sys_write(&dst_req, &retcode);
    
    if (retcode != 0) {
        buffer_puts("cp: cannot write destination file\n");
    }
}

// Built-in command: rm
void cmd_rm(struct Command *cmd) {
    if (cmd->argc < 2) {
        buffer_puts("rm: missing operand\n");
        return;
    }
    
    struct EXT2DriverRequest request = {
        .name = cmd->args[1],
        .parent_inode = cwd_inode,
        .name_len = strlen(cmd->args[1]),
    };
    
    int32_t retcode;
    sys_delete(&request, &retcode);
    
    if (retcode != 0) {
        buffer_puts("rm: cannot remove file\n");
    }
}

// Built-in command: mv
void cmd_mv(struct Command *cmd) {
    if (cmd->argc < 3) {
        buffer_puts("mv: missing operand\n");
        return;
    }
    
    // Read source file
    struct BlockBuffer dir_bl[BLOCK_COUNT];
    struct EXT2DriverRequest dir_req = {
        .buf = dir_bl,
        .parent_inode = cwd_inode,
        .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
    };
    
    int32_t retcode;
    sys_read_dir(&dir_req, &retcode);
    
    if (retcode != 0) {
        buffer_puts("mv: cannot read directory\n");
        return;
    }
    
    uint32_t src_inode = 0;
    uint8_t file_type = 0;
    for (uint32_t i = 0; i < BLOCK_COUNT * BLOCK_SIZE / sizeof(struct EXT2DirectoryEntry); i++) {
        struct EXT2DirectoryEntry *entry = (struct EXT2DirectoryEntry *)((char *)dir_bl + i * sizeof(struct EXT2DirectoryEntry));
        if (entry->inode != 0 && strcmp(entry->name, cmd->args[1]) == 0) {
            src_inode = entry->inode;
            file_type = entry->file_type;
            break;
        }
    }
    
    if (src_inode == 0) {
        buffer_puts("mv: source not found\n");
        return;
    }
    
    // Read source content
    struct BlockBuffer src_bl[BLOCK_COUNT];
    struct EXT2DriverRequest src_req = {
        .buf = src_bl,
        .parent_inode = src_inode,
        .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
    };
    
    if (file_type == EXT2_FT_REG_FILE) {
        sys_read(&src_req, &retcode);
    } else {
        sys_read_dir(&src_req, &retcode);
    }
    
    if (retcode != 0) {
        buffer_puts("mv: cannot read source\n");
        return;
    }
    
    // Write to new location
    struct EXT2DriverRequest dst_req = {
        .buf = src_bl,
        .name = cmd->args[2],
        .parent_inode = cwd_inode,
        .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
        .name_len = strlen(cmd->args[2]),
    };
    
    sys_write(&dst_req, &retcode);
    
    if (retcode != 0) {
        buffer_puts("mv: cannot write destination\n");
        return;
    }
    
    // Delete source
    struct EXT2DriverRequest del_req = {
        .name = cmd->args[1],
        .parent_inode = cwd_inode,
        .name_len = strlen(cmd->args[1]),
    };
    
    sys_delete(&del_req, &retcode);
}

// Recursive find helper
void find_recursive(uint32_t inode, const char *name, const char *current_path) {
    struct BlockBuffer bl[BLOCK_COUNT];
    struct EXT2DriverRequest request = {
        .buf = bl,
        .parent_inode = inode,
        .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
    };
    
    int32_t retcode;
    sys_read_dir(&request, &retcode);
    
    if (retcode != 0) return;
    
    for (uint32_t i = 0; i < BLOCK_COUNT * BLOCK_SIZE / sizeof(struct EXT2DirectoryEntry); i++) {
        struct EXT2DirectoryEntry *entry = (struct EXT2DirectoryEntry *)((char *)bl + i * sizeof(struct EXT2DirectoryEntry));
        
        if (entry->inode == 0 || strcmp(entry->name, ".") == 0 || strcmp(entry->name, "..") == 0) {
            continue;
        }
        
        // Check if name matches
        if (strcmp(entry->name, name) == 0) {
            buffer_puts(current_path);
            buffer_puts(entry->name);
            if (entry->file_type == EXT2_FT_DIR) {
                buffer_putchar('/');
            }
            buffer_putchar('\n');
        }
        
        // Recurse into directories
        if (entry->file_type == EXT2_FT_DIR) {
            char new_path[MAX_PATH_LENGTH];
            strcpy(new_path, current_path);
            strcat(new_path, entry->name);
            strcat(new_path, "/");
            find_recursive(entry->inode, name, new_path);
        }
    }
}

// Built-in command: find
void cmd_find(struct Command *cmd) {
    if (cmd->argc < 2) {
        buffer_puts("find: missing operand\n");
        return;
    }
    
    find_recursive(2, cmd->args[1], "/"); // Start from root
}

// Built-in command: grep
void cmd_grep(struct Command *cmd, const char *input) {
    if (cmd->argc < 2) {
        buffer_puts("grep: missing pattern\n");
        return;
    }
    
    const char *pattern = cmd->args[1];
    const char *source = input;
    
    // If we have a file argument
    if (cmd->argc >= 3) {
        // Find file in current directory
        struct BlockBuffer dir_bl[BLOCK_COUNT];
        struct EXT2DriverRequest dir_req = {
            .buf = dir_bl,
            .parent_inode = cwd_inode,
            .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
        };
        
        int32_t retcode;
        sys_read_dir(&dir_req, &retcode);
        
        if (retcode != 0) {
            buffer_puts("grep: cannot read directory\n");
            return;
        }
        
        uint32_t file_inode = 0;
        for (uint32_t i = 0; i < BLOCK_COUNT * BLOCK_SIZE / sizeof(struct EXT2DirectoryEntry); i++) {
            struct EXT2DirectoryEntry *entry = (struct EXT2DirectoryEntry *)((char *)dir_bl + i * sizeof(struct EXT2DirectoryEntry));
            if (entry->inode != 0 && strcmp(entry->name, cmd->args[2]) == 0) {
                if (entry->file_type == EXT2_FT_REG_FILE) {
                    file_inode = entry->inode;
                    break;
                }
            }
        }
        
        if (file_inode == 0) {
            buffer_puts("grep: file not found\n");
            return;
        }
        
        // Read file
        struct BlockBuffer file_bl[BLOCK_COUNT];
        struct EXT2DriverRequest file_req = {
            .buf = file_bl,
            .parent_inode = file_inode,
            .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
        };
        
        sys_read(&file_req, &retcode);
        
        if (retcode != 0) {
            buffer_puts("grep: cannot read file\n");
            return;
        }
        
        source = (const char *)file_bl;
    }
    
    // Search for pattern in each line
    char line[MAX_INPUT_LENGTH];
    int line_pos = 0;
    
    for (int i = 0; source[i] != '\0' && i < OUTPUT_BUFFER_SIZE; i++) {
        if (source[i] == '\n' || source[i] == '\0') {
            line[line_pos] = '\0';
            
            // Check if pattern exists in line
            if (strstr(line, pattern) != NULL) {
                buffer_puts(line);
                buffer_putchar('\n');
            }
            
            line_pos = 0;
        } else if (line_pos < MAX_INPUT_LENGTH - 1) {
            line[line_pos++] = source[i];
        }
    }
    
    // Handle last line if no newline at end
    if (line_pos > 0) {
        line[line_pos] = '\0';
        if (strstr(line, pattern) != NULL) {
            buffer_puts(line);
            buffer_putchar('\n');
        }
    }
}

void cmd_clear(struct Command *cmd) {
    (void)cmd;
    sys_clear_screen();  // Panggil syscall clear
}
// Execute a single command
void execute_command(struct Command *cmd, const char *input) {
    if (cmd->argc == 0) return;
    
    const char *name = cmd->args[0];
    
    if (strcmp(name, "cd") == 0) {
        cmd_cd(cmd);
    } else if (strcmp(name, "ls") == 0) {
        cmd_ls(cmd);
    } else if (strcmp(name, "mkdir") == 0) {
        cmd_mkdir(cmd);
    } else if (strcmp(name, "cat") == 0) {
        cmd_cat(cmd);
    } else if (strcmp(name, "cp") == 0) {
        cmd_cp(cmd);
    } else if (strcmp(name, "rm") == 0) {
        cmd_rm(cmd);
    } else if (strcmp(name, "mv") == 0) {
        cmd_mv(cmd);
    } else if (strcmp(name, "find") == 0) {
        cmd_find(cmd);
    } else if (strcmp(name, "grep") == 0) {
        cmd_grep(cmd, input);
    } else if (strcmp(name, "clear") == 0) {
        // Clear screen (optional feature)
        cmd_clear(cmd);
    } else if (strcmp(name, "help") == 0) {
        buffer_puts("Available commands:\n");
        buffer_puts("  cd <dir>       - Change directory\n");
        buffer_puts("  ls             - List directory contents\n");
        buffer_puts("  mkdir <dir>    - Create directory\n");
        buffer_puts("  cat <file>     - Display file contents\n");
        buffer_puts("  cp <src> <dst> - Copy file\n");
        buffer_puts("  rm <file>      - Remove file\n");
        buffer_puts("  mv <src> <dst> - Move/rename file\n");
        buffer_puts("  find <name>    - Find file/directory\n");
        buffer_puts("  grep <pattern> - Search for pattern\n");
        buffer_puts("  clear          - Clear screen\n");
        buffer_puts("  help           - Show this help\n");
    } else {
        buffer_puts(name);
        buffer_puts(": command not found\n");
    }
}

// Execute pipeline of commands
void execute_pipeline(struct Command *commands, int cmd_count) {
    char pipeline_buffer[OUTPUT_BUFFER_SIZE];
    
    for (int i = 0; i < cmd_count; i++) {
        buffer_clear();
        
        if (i == 0) {
            // First command, no input
            execute_command(&commands[i], "");
        } else {
            // Use output from previous command as input
            execute_command(&commands[i], pipeline_buffer);
        }
        
        // Save output for next command in pipeline
        if (i < cmd_count - 1) {
            memcpy(pipeline_buffer, output_buffer, output_pos);
            pipeline_buffer[output_pos] = '\0';
        }
    }
    
    // Flush final output
    buffer_flush();
}

// Display splash screen
void show_splash() {
    sys_puts("\n", 1, 0x0F);
    sys_puts("========================================\n", 41, 0x0B);
    sys_puts("    Welcome to Custom Shell v1.0\n", 36, 0x0E);
    sys_puts("========================================\n", 41, 0x0B);
    sys_puts("\n", 1, 0x0F);
    sys_puts("Type 'help' for available commands\n", 36, 0x07);
    sys_puts("\n", 1, 0x0F);
}

int main(void) {
    // Activate keyboard
    sys_activate_keyboard();
    
    // Clear screen saat masuk user mode
    sys_clear_screen();
    
    // Show splash screen
    show_splash();
    
    // Main REPL loop
    struct Token tokens[MAX_TOKENS];
    struct Command commands[MAX_COMMANDS];
    
    while (true) {
        // Clear buffers
        memset(input_buffer, 0, MAX_INPUT_LENGTH);
        buffer_clear();
        sys_puts("OS1987@OS-IF2230", 17, 0x0A);
        
        // Print prompt with current working directory
        print_prompt();
        
        // Read input line ← INI SUDAH BENAR
        read_line(input_buffer, MAX_INPUT_LENGTH);
        
        // Skip empty input
        if (input_buffer[0] == '\0') {
            continue;
        }
        
        // Tokenize input
        int token_count = tokenize(input_buffer, tokens, MAX_TOKENS);
        
        if (token_count == 0) {
            continue;
        }
        
        // Parse pipeline
        int cmd_count = parse_pipeline(tokens, token_count, commands);
        
        // Execute pipeline
        execute_pipeline(commands, cmd_count);
    }
    
    return 0;
}