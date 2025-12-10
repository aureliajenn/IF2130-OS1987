#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include "header/filesystem/ext2.h"
#include "header/process/process.h"
#include "header/stdlib/stdtype.h"
#include "header/stdlib/string.h"

// Shell constants
#define MAX_NAME_LEN 255
#define MAX_INPUT_LENGTH 256
#define MAX_TOKENS 32
#define MAX_COMMANDS 16
#define OUTPUT_BUFFER_SIZE 8192
#define MAX_PATH_LENGTH 256
#define BLOCK_COUNT 16

// do_syscall wrapper
void do_syscall(uint32_t eax, uint32_t ebx, uint32_t ecx, uint32_t edx) {
    __asm__ volatile("mov %0, %%ebx" : : "r"(ebx));
    __asm__ volatile("mov %0, %%ecx" : : "r"(ecx));
    __asm__ volatile("mov %0, %%edx" : : "r"(edx));
    __asm__ volatile("mov %0, %%eax" : : "r"(eax));
    __asm__ volatile("int $0x30");
}

// Helper do_syscalls (note: retcode pointers expect int8_t in kernel)
void sys_read(struct EXT2DriverRequest *request, int8_t *retcode) {
    do_syscall(0, (uint32_t)request, (uint32_t)retcode, 0);
}

void sys_read_dir(struct EXT2DriverRequest *request, int8_t *retcode) {
    do_syscall(1, (uint32_t)request, (uint32_t)retcode, 0);
}

void sys_write(struct EXT2DriverRequest *request, int8_t *retcode) {
    do_syscall(2, (uint32_t)request, (uint32_t)retcode, 0);
}

void sys_delete(struct EXT2DriverRequest *request, int8_t *retcode) {
    do_syscall(3, (uint32_t)request, (uint32_t)retcode, 0);
}

void sys_get_keyboard(char *buf) {
    do_syscall(4, (uint32_t)buf, 0, 0);
}

void sys_putchar(char c, uint32_t color) {
    do_syscall(5, (uint32_t)c, color, 0);
}

void sys_puts(char *str, uint32_t len, uint32_t color) {
    do_syscall(6, (uint32_t)str, len, color);
}

void sys_activate_keyboard() {
    do_syscall(7, 0, 0, 0);
}

void sys_move_cursor(uint32_t row, uint32_t col) {
    do_syscall(8, row, col, 0);
}

void sys_clear_screen() {
    do_syscall(9, 0, 0, 0);
}

void sys_exit_process(int32_t exit_code){
    do_syscall(10, (uint32_t) exit_code,0,0);
    while(1) __asm__("hlt");

}

int32_t sys_create_process(struct EXT2DriverRequest *req){
    int32_t retcode;
    do_syscall(11, (uint32_t)req, (uint32_t)&retcode, 0);
    return retcode;
}

int32_t sys_process_destroy(uint32_t pid){
    int32_t retcode;
    do_syscall(12, pid, (uint32_t)&retcode, 0);
    return retcode;
}

void sys_get_info_process(struct ProcessControlBlock *buffer, int *count){
    do_syscall(13, (uint32_t)buffer, (uint32_t)count, 0);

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

void buffer_put_uint_dec(uint32_t v) {
    char tmp[12];
    int p = 0;
    if (v == 0) {
        buffer_putchar('0');
        return;
    }
    while (v > 0 && p < (int)sizeof(tmp)-1) {
        tmp[p++] = '0' + (v % 10);
        v /= 10;
    }
    for (int i = p-1; i >= 0; --i) buffer_putchar(tmp[i]);
}

void buffer_flush() {
    if (output_pos > 0) {
        sys_puts(output_buffer, output_pos, 0x0F);
        buffer_clear();
    }
}

void print_prompt() {
    sys_puts(cwd_path, strlenCustom(cwd_path), 0x0B);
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
        } else if ((unsigned char)c >= 32 && (unsigned char)c <= 126 && pos < max_len - 1) {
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
// ===HELPER===
bool validate_filename(const char *name) {
    uint32_t len = strlenCustom(name);

    if (len == 0) {
        buffer_puts("error: filename cannot be empty\n");
        return false;
    }

    if (len > MAX_NAME_LEN) {
        buffer_puts("error: filename too long (max ");
        buffer_put_uint_dec(MAX_NAME_LEN);
        buffer_puts(" characters)\n");
        return false;
    }

    return true;
}
// Cari entry name di direktori inode_dir. Jika ditemukan, set type_out (file_type) dan kembalikan inode.
// Mengembalikan 0 jika tidak ditemukan.
static uint32_t find_entry_in_dir(uint32_t parent_inode, const char *name, uint8_t *out_ftype) {
    struct BlockBuffer dir_bl[BLOCK_COUNT];
    struct EXT2DriverRequest req = {
        .buf = dir_bl,
        .name = "",
        .name_len = 0,
        .parent_inode = parent_inode,
        .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
        .is_directory = true
    };
    int8_t rc;
    sys_read_dir(&req, &rc);
    if (rc != 0) return 0;

    uint8_t *buf = (uint8_t*)dir_bl;
    uint32_t off = 0;
    while (off + 8 <= BLOCK_SIZE * BLOCK_COUNT) {
        struct EXT2DirectoryEntry *e = (struct EXT2DirectoryEntry*)(buf + off);
        if (e->rec_len < 8 || e->rec_len > BLOCK_SIZE * BLOCK_COUNT - off) break;

        if (e->inode != 0 && e->name_len > 0) {
            char ename[256];
            uint8_t nl = e->name_len;
            for (uint8_t i=0;i<nl;i++) ename[i] = e->name[i];
            ename[nl] = '\0';
            if (strcmp(ename, name) == 0) {
                if (out_ftype) *out_ftype = e->file_type;
                return e->inode;
            }
        }
        off += e->rec_len;
    }
    return 0;
}

// Cari entry ".." di directory inode dan kembalikan inode parent.
// Jika gagal, kembalikan 0.
uint32_t get_parent_inode(uint32_t inode_dir) {
    struct BlockBuffer bl[BLOCK_COUNT];
    struct EXT2DriverRequest req = {
        .buf = bl,
        .name = "",
        .name_len = 0,
        .parent_inode = inode_dir,
        .buffer_size = BLOCK_SIZE,
        .is_directory = true
    };
    int8_t rc;
    sys_read_dir(&req, &rc);
    if (rc != 0) return 0;

    uint8_t *buf = (uint8_t *)bl;
    uint32_t offset = 0;
    while (offset + 8 <= BLOCK_SIZE) {
        struct EXT2DirectoryEntry *e = (struct EXT2DirectoryEntry*)(buf + offset);
        if (e->rec_len < 8) break;
        if (e->inode != 0 && e->name_len == 2 && e->name[0]=='.' && e->name[1]=='.') {
            return e->inode;
        }
        offset += e->rec_len;
    }
    return 0;
}

static int resolve_path(const char *path, uint32_t start_inode,
                        uint32_t *out_parent_inode, uint32_t *out_target_inode,
                        char *out_name, uint8_t *out_ftype)
{
    if (!path || path[0] == '\0') return -1;
    if (path[0] == '/') {
        return -1;
    }

    uint32_t current = start_inode;
    char seg[256];
    int spos = 0;
    int i = 0;
    for (i = 0; ; ++i) {
        char c = path[i];
        if (c == '/' || c == '\0') {
            if (spos == 0) {
                // allow repeated slashes, skip
                if (c == '\0') break;
                continue;
            }
            seg[spos] = '\0';
            spos = 0;

            // search seg in current directory
            uint8_t ftype = 0;
            uint32_t inode = find_entry_in_dir(current, seg, &ftype);
            if (inode == 0) {
                // not found
                if (c == '\0') {
                    // parent is current; target is seg (does not exist)
                    if (out_parent_inode) *out_parent_inode = current;
                    if (out_target_inode) *out_target_inode = 0;
                    if (out_ftype) *out_ftype = 0;
                    if (out_name) {
                        int l = 0;
                        while (seg[l]) { out_name[l] = seg[l]; l++; }
                        out_name[l] = '\0';
                    }
                    return 0;
                } else {
                    // intermediate missing -> error
                    return -1;
                }
            } else {
                // found this component; move to it
                current = inode;
                if (c == '\0') {
                    // full matched: target exists
                    if (out_parent_inode) *out_parent_inode = current;
                    if (out_target_inode) *out_target_inode = current;
                    if (out_ftype) *out_ftype = ftype;
                    if (out_name) out_name[0] = '\0';
                    return 0;
                }
            }
            if (c == '\0') break;
        } else {
            if (spos < (int)sizeof(seg)-1) seg[spos++] = c;
        }
        if (c == '\0') break;
    }

    // fallback error
    return -1;
}

static void split_parent_basename(const char *path, char *parent_out, char *base_out) {
    int L = strlenCustom((char*)path);
    int last_slash = -1;
    for (int i = 0; i < L; i++) if (path[i] == '/') last_slash = i;

    if (last_slash == -1) {
        strcpy(parent_out, ".");
        strcpy(base_out, path);
        return;
    }

    if (last_slash == 0) {
        strcpy(parent_out, "/");
    } else {
        int p = 0;
        for (int i = 0; i < last_slash; i++) parent_out[p++] = path[i];
        parent_out[p] = '\0';
    }

    int q = 0;
    for (int i = last_slash + 1; i < L; i++) base_out[q++] = path[i];
    base_out[q] = '\0';
}

uint32_t resolve_target_path(const char *dst, char *out_name, size_t out_name_sz) {
    // If dst begins with "../"
    if (strncmp(dst, "../", 3) == 0 || strcmp(dst, "..") == 0) {
        uint32_t parent = get_parent_inode(cwd_inode);
        if (parent == 0) return 0;
        if (strcmp(dst, "..") == 0) {
            // move into parent with same name? caller will handle (use same filename)
            out_name[0] = '\0';
            return parent;
        }
        // dst like ../newname
        const char *name = dst + 3;
        if (!validate_filename(name)) return 0;
        strncpy(out_name, name, out_name_sz-1);
        out_name[out_name_sz-1] = '\0';
        return parent;
    }

    // If contains '/' (single-level only), split
    const char *slash = NULL;
    for (const char *p = dst; *p; ++p) if (*p == '/') { slash = p; break; }

    if (slash != NULL) {
        // split into dir part and name part
        size_t dlen = slash - dst;
        if (dlen == 0) return 0;
        char dirbuf[256]; if (dlen >= sizeof(dirbuf)) return 0;
        memcpy(dirbuf, dst, dlen); dirbuf[dlen] = '\0';
        // name after slash (could be empty if ends with '/')
        const char *namepart = slash + 1;
        // find dir in cwd
        uint8_t dir_type;
        uint32_t dir_inode = find_entry_in_dir(cwd_inode, dirbuf, &dir_type);
        if (dir_inode == 0 || dir_type != EXT2_FT_DIR) return 0;
        if (*namepart == '\0') {
            out_name[0] = '\0';
            return dir_inode; // move into dir
        } else {
            if (!validate_filename(namepart)) return 0;
            strncpy(out_name, namepart, out_name_sz-1);
            out_name[out_name_sz-1] = '\0';
            return dir_inode;
        }
    }

    // No slash: check if dst exists and it's a directory
    uint8_t dst_type;
    uint32_t dst_inode = find_entry_in_dir(cwd_inode, dst, &dst_type);
    if (dst_inode != 0 && dst_type == EXT2_FT_DIR) {
        out_name[0] = '\0';
        return dst_inode; // move into this dir
    }

    // Otherwise target is in cwd with a name dst
    if (!validate_filename(dst)) return 0;
    strncpy(out_name, dst, out_name_sz-1);
    out_name[out_name_sz-1] = '\0';
    return cwd_inode;
}

// Resolve a single-level name in cwd into inode (no slashes)
uint32_t lookup_in_cwd(const char *name, uint8_t *type_out) {
    struct BlockBuffer blk[BLOCK_COUNT];
    struct EXT2DriverRequest req = {
        .buf = blk,
        .name = "",
        .name_len = 0,
        .parent_inode = cwd_inode,
        .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
        .is_directory = true
    };

    int8_t ret;
    sys_read_dir(&req, &ret);
    if (ret != 0) return 0;

    uint8_t *buf = (uint8_t*)blk;
    uint32_t offset = 0;

    while (offset + 8 <= BLOCK_SIZE * BLOCK_COUNT) {
        struct EXT2DirectoryEntry *e = (struct EXT2DirectoryEntry*)(buf+offset);
        if (e->rec_len < 8) break;

        if (e->inode != 0) {
            char tmp[256];
            uint8_t len = e->name_len;
            for (uint8_t i = 0; i < len; i++) tmp[i] = e->name[i];
            tmp[len] = 0;

            if (strcmp(tmp, name) == 0) {
                if (type_out) *type_out = e->file_type;
                return e->inode;
            }
        }
        offset += e->rec_len;
    }

    return 0;   // not found
}

void int_to_string(int32_t num, char *str) {
    if (num == 0) {
        str[0] = '0';
        str[1] = '\0';
        return;
    }
    
    int i = 0;
    int is_negative = 0;
    
    if (num < 0) {
        is_negative = 1;
        num = -num;
    }
    
    char temp[12];
    while (num > 0) {
        temp[i++] = '0' + (num % 10);
        num /= 10;
    }
    
    int j = 0;
    if (is_negative) str[j++] = '-';
    
    // Reverse
    for (int k = i - 1; k >= 0; k--) {
        str[j++] = temp[k];
    }
    str[j] = '\0';
}

// Convert string to integer
int32_t string_to_int(const char *str) {
    int32_t result = 0;
    int is_negative = 0;
    int i = 0;
    
    if (str[0] == '-') {
        is_negative = 1;
        i = 1;
    }
    
    while (str[i] >= '0' && str[i] <= '9') {
        result = result * 10 + (str[i] - '0');
        i++;
    }
    
    return is_negative ? -result : result;
}

// Built-in command: cd
void cmd_cd(struct Command *cmd) {
    if (cmd->argc < 2) {
        buffer_puts("cd: missing operand\n");
        return;
    }

    char *path = cmd->args[1];

    // reject absolute path (per spec)
    if (path[0] == '/') {
        buffer_puts("cd: absolute path not allowed\n");
        return;
    }

    // make a local copy we can mutate (we must not modify cmd->args directly)
    char local[512];
    int plen = strlenCustom(path);
    if (plen >= (int)sizeof(local)) {
        buffer_puts("cd: path too long\n");
        return;
    }
    strcpy(local, path);

    // remove trailing slashes (but keep single '/' if path were "/" — though absolute not allowed)
    while ((int)strlenCustom(local) > 1) {
        int l = strlenCustom(local);
        if (local[l-1] == '/') local[l-1] = '\0';
        else break;
    }

    // quick handle "." only
    if (strcmp(local, ".") == 0) return;

    // We'll simulate walking segments from current cwd.
    uint32_t simulated_inode = cwd_inode;
    char simulated_path[MAX_PATH_LENGTH];
    // start simulated_path with current cwd_path
    strcpy(simulated_path, cwd_path);

    char seg[256];
    int s = 0;
    for (int i = 0; ; i++) {
        char c = local[i];

        if (c == '/' || c == '\0') {
            if (s == 0) {
                if (c == '\0') break; // ignore empty segment
                continue;
            }

            seg[s] = '\0';
            s = 0;

            // handle "."
            if (strcmp(seg, ".") == 0) {
                // do nothing
            }
            // handle ".."
            else if (strcmp(seg, "..") == 0) {
                // read current directory to find ".." entry
                struct BlockBuffer buf[BLOCK_COUNT];
                struct EXT2DriverRequest req = {
                    .buf = buf,
                    .name = "",
                    .name_len = 0,
                    .parent_inode = simulated_inode,
                    .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
                    .is_directory = true
                };
                int8_t rc;
                sys_read_dir(&req, &rc);
                if (rc != 0) {
                    buffer_puts("cd: cannot read directory\n");
                    return;
                }

                // find ".." entry
                uint8_t *p = (uint8_t*)buf;
                uint32_t off = 0;
                uint32_t parent_inode = simulated_inode;
                bool found = false;

                while (off + 8 <= BLOCK_SIZE * BLOCK_COUNT) {
                    struct EXT2DirectoryEntry *e = (struct EXT2DirectoryEntry*)(p + off);
                    if (e->rec_len < 8) break;
                    if (e->inode != 0 && e->name_len == 2 && e->name[0]=='.' && e->name[1]=='.') {
                        parent_inode = e->inode;
                        found = true;
                        break;
                    }
                    off += e->rec_len;
                }

                if (!found) {
                    // Shouldn't normally happen; keep simulated_inode unchanged
                    parent_inode = simulated_inode;
                }

                // update simulated_inode and simulated_path (remove last component)
                simulated_inode = parent_inode;

                // Update simulated_path: remove trailing component
                if (strcmp(simulated_path, "/") == 0 || strcmp(simulated_path, "") == 0) {
                    strcpy(simulated_path, "/");
                } else {
                    int lenp = strlenCustom(simulated_path);
                    // remove trailing slash if any
                    if (lenp > 1 && simulated_path[lenp-1] == '/') simulated_path[lenp-1] = '\0';
                    // find last slash
                    int last = -1;
                    for (int j = strlenCustom(simulated_path)-1; j >= 0; j--) {
                        if (simulated_path[j] == '/') { last = j; break; }
                    }
                    if (last <= 0) {
                        // becomes root
                        strcpy(simulated_path, "/");
                    } else {
                        // keep up to last slash (inclusive)
                        simulated_path[last+1] = '\0';
                    }
                }
            }
            // normal directory name
            else {
                uint8_t ftype = 0;
                uint32_t inode = find_entry_in_dir(simulated_inode, seg, &ftype);
                if (inode == 0 || ftype != EXT2_FT_DIR) {
                    buffer_puts("cd: no such directory: ");
                    buffer_puts(seg);
                    buffer_putchar('\n');
                    return;
                }

                simulated_inode = inode;

                // update simulated_path by appending seg + '/'
                if (strcmp(simulated_path, "/") == 0 || simulated_path[0] == '\0') {
                    // root -> "/seg/"
                    int p = 0;
                    simulated_path[p++] = '/';
                    int k = 0;
                    while (seg[k]) { simulated_path[p++] = seg[k++]; }
                    simulated_path[p++] = '/';
                    simulated_path[p] = '\0';
                } else {
                    // ensure there's trailing slash
                    int lp = strlenCustom(simulated_path);
                    if (simulated_path[lp-1] != '/') {
                        if (lp + 1 < (int)sizeof(simulated_path)) {
                            simulated_path[lp] = '/';
                            simulated_path[lp+1] = '\0';
                            lp++;
                        }
                    }
                    // append seg and slash
                    int p = strlenCustom(simulated_path);
                    int k = 0;
                    while (seg[k] && p < (int)sizeof(simulated_path)-2) simulated_path[p++] = seg[k++];
                    simulated_path[p++] = '/';
                    simulated_path[p] = '\0';
                }
            }

            if (c == '\0') break;
        } else {
            if (s < (int)sizeof(seg)-1) seg[s++] = c;
        }
    }

    // If we reached here, all segments valid: commit simulated values
    cwd_inode = simulated_inode;
    // normalize simulated_path: if empty -> "/"
    if (simulated_path[0] == '\0') strcpy(cwd_path, "/");
    else strcpy(cwd_path, simulated_path);
}


// Built-in command: ls
void cmd_ls(struct Command *cmd) {
    uint32_t target_inode = cwd_inode;
    uint32_t parent_inode = 0;
    char fname[256];
    uint8_t ftype = 0;

    // If ls has argument → treat as path
    if (cmd->argc >= 2) {
        char *path = cmd->args[1];

        int r = resolve_path(path, cwd_inode, &parent_inode, &target_inode, fname, &ftype);

        if (r != 0) {
            buffer_puts("ls: cannot access: no such file or directory\n");
            return;
        }

        // If resolves to a file → cannot ls
        if (target_inode != 0 && ftype == EXT2_FT_REG_FILE) {
            buffer_puts(fname);
            buffer_puts("\n");
            return;
        }
    }

    // Now: target_inode must be a directory
    struct BlockBuffer dir_buf[BLOCK_COUNT];

    struct EXT2DriverRequest req = {
        .buf = dir_buf,
        .name = "",
        .name_len = 0,
        .parent_inode = target_inode,
        .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
        .is_directory = true
    };

    int8_t rc;
    sys_read_dir(&req, &rc);

    if (rc != 0) {
        buffer_puts("ls: cannot read directory\n");
        return;
    }

    // Iterate directory entries
    uint8_t *ptr = (uint8_t *)dir_buf;
    uint32_t off = 0;

    while (off + 8 <= BLOCK_SIZE * BLOCK_COUNT) {
        struct EXT2DirectoryEntry *e = (struct EXT2DirectoryEntry *)(ptr + off);

        if (e->rec_len < 8)
            break;

        if (e->inode != 0 && e->name_len > 0) {
            char namebuf[256];
            for (uint8_t i = 0; i < e->name_len; i++)
                namebuf[i] = e->name[i];
            namebuf[e->name_len] = '\0';

            // Skip "." and ".."
            if (strcmp(namebuf, ".") != 0 && strcmp(namebuf, "..") != 0) {
                buffer_puts(namebuf);

                if (e->file_type == EXT2_FT_DIR)
                    buffer_puts("/");

                buffer_puts(" ");
            }
        }

        off += e->rec_len;
    }

    buffer_puts("\n");
}

// Built-in command: mkdir
void cmd_mkdir(struct Command *cmd) {
    if (cmd->argc < 2) {
        buffer_puts("mkdir: missing operand\n");
        return;
    }

    const char *path = cmd->args[1];
    uint32_t parent, target;
    uint8_t ft;
    char name[256];

    if (resolve_path(path, cwd_inode, &parent, &target, name, &ft) != 0) {
        buffer_puts("mkdir: cannot create '");
        buffer_puts((char*)path);
        buffer_puts("'\n");
        return;
    }

    if (target != 0) {
        buffer_puts("mkdir: already exists\n");
        return;
    }

    struct EXT2DriverRequest r = {
        .buf = NULL,
        .name = name,
        .name_len = strlenCustom(name),
        .parent_inode = parent,
        .buffer_size = 0,
        .is_directory = true
    };

    int8_t rc;
    sys_write(&r, &rc);

    if (rc != 0)
        buffer_puts("mkdir: failed\n");
}

// Built-in command: cat
void cmd_cat(struct Command *cmd) {
    if (cmd->argc < 2) {
        buffer_puts("cat: missing operand\n");
        return;
    }

    const char *path = cmd->args[1];

    char parentpath[256], basename[256];
    split_parent_basename(path, parentpath, basename);

    uint32_t parent, tgt;
    uint8_t ft;
    char tmp[256];

    if (strcmp(parentpath, ".") == 0) {
        parent = cwd_inode;
    } else {
        if (resolve_path(parentpath, cwd_inode, &parent, &tgt, tmp, &ft) != 0) {
            buffer_puts("cat: no such file\n");
            return;
        }
    }

    uint8_t file_ft;
    uint32_t inode = find_entry_in_dir(parent, basename, &file_ft);

    if (!inode || file_ft != EXT2_FT_REG_FILE) {
        buffer_puts("cat: invalid file\n");
        return;
    }

    struct BlockBuffer buf[BLOCK_COUNT];

    struct EXT2DriverRequest r = {
        .buf = buf,
        .name = basename,
        .name_len = strlenCustom(basename),
        .parent_inode = parent,
        .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
        .is_directory = false
    };

    int8_t rc;
    sys_read(&r, &rc);

    if (rc != 0) {
        buffer_puts("cat: cannot read\n");
        return;
    }

    char *p = (char*)buf;
    for (uint32_t i = 0; i < BLOCK_SIZE * BLOCK_COUNT; i++) {
        if (p[i] == '\0') break;
        buffer_putchar(p[i]);
    }
}

void cmd_exec(struct Command *cmd) {
    if (cmd->argc < 2) {
        buffer_puts("exec: missing operand\n");
        buffer_puts("Usage: exec <program_name>\n");
        return;
    }

    char *program_name = cmd->args[1];
    
    if (!validate_filename(program_name)) {
        return;
    }
    
    uint8_t file_type;
    uint32_t file_inode = find_entry_in_dir(cwd_inode, program_name, &file_type);
    
    if (file_inode == 0) {
        buffer_puts("exec: ");
        buffer_puts(program_name);
        buffer_puts(": file not found\n");
        return;
    }
    
    if (file_type != EXT2_FT_REG_FILE) {
        buffer_puts("exec: ");
        buffer_puts(program_name);
        buffer_puts(": not a regular file\n");
        return;
    }
    
    struct EXT2DriverRequest req;
    req.parent_inode = cwd_inode;
    req.buffer_size = 0; // Kernel will handle loading
    
    int name_len = 0;
    while (program_name[name_len] != '\0' && name_len < 255) {
        req.name[name_len] = program_name[name_len];
        name_len++;
    }
    req.name[name_len] = '\0';
    req.name_len = name_len;
    
    int32_t result = sys_create_process(&req);
    
    switch (result) {
        case 0: // PROCESS_CREATE_SUCCESS
            buffer_puts("Process '");
            buffer_puts(program_name);
            buffer_puts("' created successfully\n");
            break;
        case 1: // PROCESS_CREATE_FAIL_MAX_PROCESS_EXCEEDED
            buffer_puts("exec: maximum process count exceeded\n");
            break;
        case 2: // PROCESS_CREATE_FAIL_INVALID_ENTRYPOINT
            buffer_puts("exec: invalid entrypoint (not a valid executable)\n");
            break;
        case 3: // PROCESS_CREATE_FAIL_NOT_ENOUGH_MEMORY
            buffer_puts("exec: not enough memory\n");
            break;
        case 4: // PROCESS_CREATE_FAIL_FS_READ_FAILURE
            buffer_puts("exec: failed to read file from filesystem\n");
            break;
        default:
            buffer_puts("exec: unknown error (code ");
            buffer_put_uint_dec((uint32_t)result);
            buffer_puts(")\n");
    }
}

void cmd_ps(struct Command *cmd) {
    (void)cmd; // Unused parameter
    
    struct ProcessControlBlock process_buffer[16]; // PROCESS_COUNT_MAX = 16
    int process_count = 0;
    
    sys_get_info_process(process_buffer, &process_count);
    
    if (process_count == 0) {
        buffer_puts("No active processes\n");
        return;
    }
    
    buffer_puts("PID  STATE   NAME\n");
    buffer_puts("---  ------  --------\n");
    
    for (int i = 0; i < process_count; i++) {
        char pid_str[12];
        int_to_string((int32_t)process_buffer[i].metadata.pid, pid_str);
        
        int pid_len = strlenCustom(pid_str);
        for (int j = 0; j < 3 - pid_len; j++) {
            buffer_putchar(' ');
        }
        buffer_puts(pid_str);
        buffer_puts("  ");
        
        const char *state_str;
        switch (process_buffer[i].metadata.cur_state) {
            case 0: state_str = "READY "; break;  // READY
            case 1: state_str = "RUN   "; break;  // RUNNING
            case 2: state_str = "BLOCK "; break;  // BLOCKED
            default: state_str = "???   "; break;
        }
        buffer_puts((char*)state_str);
        buffer_puts("  ");
        
        for (int j = 0; j < 8 && process_buffer[i].metadata.name[j] != '\0'; j++) {
            buffer_putchar(process_buffer[i].metadata.name[j]);
        }
        
        buffer_putchar('\n');
    }
}

void cmd_kill(struct Command *cmd) {
    if (cmd->argc < 2) {
        buffer_puts("kill: missing operand\n");
        buffer_puts("Usage: kill <pid>\n");
        return;
    }
    
    char *pid_str = cmd->args[1];
    
    int i = 0;
    if (pid_str[0] == '-') i = 1; // Allow negative (though PID shouldn't be)
    
    bool is_valid = true;
    while (pid_str[i] != '\0') {
        if (pid_str[i] < '0' || pid_str[i] > '9') {
            is_valid = false;
            break;
        }
        i++;
    }
    
    if (!is_valid || pid_str[0] == '\0') {
        buffer_puts("kill: invalid PID '");
        buffer_puts(pid_str);
        buffer_puts("'\n");
        return;
    }
    
    uint32_t pid = (uint32_t)string_to_int(pid_str);
    
    int32_t result = sys_process_destroy(pid);
    
    if (result == 1) {
        buffer_puts("Process ");
        buffer_puts(pid_str);
        buffer_puts(" terminated successfully\n");
    } else {
        buffer_puts("kill: failed to terminate process ");
        buffer_puts(pid_str);
        buffer_puts(" (process not found or cannot be killed)\n");
    }
}


// Built-in command: cp
bool cp_file_in_dir(uint32_t src_parent, const char *src_name, uint32_t dst_parent, const char *dst_name) {
    // Read source file into buffer
    struct BlockBuffer filebuf[BLOCK_COUNT];
    struct EXT2DriverRequest read_req = {
        .buf = filebuf,
        .name = (char*)src_name,
        .name_len = strlenCustom(src_name),
        .parent_inode = src_parent,
        .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
        .is_directory = false
    };
    int8_t rc;
    sys_read(&read_req, &rc);
    if (rc != 0) {
        buffer_puts("cp: cannot read source file\n");
        return false;
    }

    // Write destination
    struct EXT2DriverRequest write_req = {
        .buf = filebuf,
        .name = (char*)dst_name,
        .name_len = strlenCustom(dst_name),
        .parent_inode = dst_parent,
        .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
        .is_directory = false
    };
    sys_write(&write_req, &rc);
    if (rc != 0) {
        buffer_puts("cp: cannot write destination file\n");
        return false;
    }
    return true;
}

bool cp_directory_recursive(uint32_t src_inode, const char *dst_name, uint32_t dst_parent) {
    // create new directory in dst_parent with dst_name
    struct EXT2DriverRequest mk = {
        .buf = NULL,
        .name = (char*)dst_name,
        .name_len = strlenCustom(dst_name),
        .parent_inode = dst_parent,
        .buffer_size = 0,
        .is_directory = true
    };
    int8_t rc;
    sys_write(&mk, &rc);
    if (rc != 0) {
        buffer_puts("cp: cannot create destination folder\n");
        return false;
    }

    // find new dir inode
    uint8_t t;
    uint32_t new_dir = find_entry_in_dir(dst_parent, dst_name, &t);
    if (new_dir == 0) {
        buffer_puts("cp: cannot locate created folder\n");
        return false;
    }

    // read source directory
    struct BlockBuffer bl[BLOCK_COUNT];
    struct EXT2DriverRequest rd = {
        .buf = bl,
        .name = "",
        .name_len = 0,
        .parent_inode = src_inode,
        .buffer_size = BLOCK_SIZE,
        .is_directory = true
    };
    sys_read_dir(&rd, &rc);
    if (rc != 0) return false;

    uint8_t *buf = (uint8_t*)bl;
    uint32_t offset = 0;
    while (offset + 8 <= BLOCK_SIZE) {
        struct EXT2DirectoryEntry *e = (struct EXT2DirectoryEntry*)(buf + offset);
        if (e->rec_len < 8) break;
        if (e->inode != 0 && e->name_len > 0) {
            // skip "." and ".."
            if (e->name_len == 1 && e->name[0]=='.') { offset += e->rec_len; continue; }
            if (e->name_len == 2 && e->name[0]=='.' && e->name[1]=='.') { offset += e->rec_len; continue; }

            char namebuf[256];
            uint8_t nlen = e->name_len;
            for (uint8_t i=0;i<nlen;i++) namebuf[i]=e->name[i];
            namebuf[nlen]=0;

            if (e->file_type == EXT2_FT_REG_FILE) {
                cp_file_in_dir(src_inode, namebuf, new_dir, namebuf);
            } else if (e->file_type == EXT2_FT_DIR) {
                cp_directory_recursive(e->inode, namebuf, new_dir);
            }
        }
        offset += e->rec_len;
    }
    return true;
}


void cmd_cp(struct Command *cmd) {
    if (cmd->argc < 3) {
        buffer_puts("cp: missing operand\n");
        return;
    }

    char *src = cmd->args[1];
    char *dst = cmd->args[2];

    // Find source inside cwd
    uint8_t src_type = 0;
    uint32_t src_inode = find_entry_in_dir(cwd_inode, src, &src_type);
    if (src_inode == 0) {
        buffer_puts("cp: source not found\n");
        return;
    }

    // Resolve destination path (single-level + slash + ..)
    char dst_name[256];
    uint32_t dst_parent = resolve_target_path(dst, dst_name, sizeof(dst_name));
    if (dst_parent == 0) {
        buffer_puts("cp: invalid destination\n");
        return;
    }

    // If dst_name empty → destination is a folder (move inside)
    if (dst_name[0] == '\0') {
        // use same name as source
        if (src_type == EXT2_FT_REG_FILE) {
            cp_file_in_dir(cwd_inode, src, dst_parent, src);
        } else {
            cp_directory_recursive(src_inode, src, dst_parent);
        }
        return;
    }

    // If dst_name given and already exists and is dir => treat as folder
    uint8_t found_type;
    uint32_t maybe = find_entry_in_dir(dst_parent, dst_name, &found_type);
    if (maybe != 0 && found_type == EXT2_FT_DIR) {
        // put into that directory
        if (src_type == EXT2_FT_REG_FILE) {
            cp_file_in_dir(cwd_inode, src, maybe, src);
        } else {
            cp_directory_recursive(src_inode, src, maybe);
        }
        return;
    }

    // else: create dst_name in dst_parent
    if (src_type == EXT2_FT_REG_FILE) {
        cp_file_in_dir(cwd_inode, src, dst_parent, dst_name);
    } else {
        cp_directory_recursive(src_inode, dst_name, dst_parent);
    }
}



// Built-in command: rm
void cmd_rm(struct Command *cmd) {
    if (cmd->argc < 2) {
        buffer_puts("rm: missing operand\n");
        return;
    }

    for (int i = 1; i < cmd->argc; i++) {
        const char *path = cmd->args[i];
        char pp[256], bb[256];

        split_parent_basename(path, pp, bb);

        uint32_t parent, tgt;
        uint8_t ft;
        char tmp[256];

        if (strcmp(pp, ".") == 0) parent = cwd_inode;
        else {
            if (resolve_path(pp, cwd_inode, &parent, &tgt, tmp, &ft) != 0) {
                buffer_puts("rm: ");
                buffer_puts((char*)path);
                buffer_puts(": no such file\n");
                continue;
            }
        }

        uint8_t ftt;
        uint32_t inode = find_entry_in_dir(parent, bb, &ftt);

        if (!inode) {
            buffer_puts("rm: ");
            buffer_puts((char*)path);
            buffer_puts(": no such file\n");
            continue;
        }

        struct EXT2DriverRequest del = {
            .buf = NULL,
            .name = bb,
            .name_len = strlenCustom(bb),
            .parent_inode = parent,
            .buffer_size = 0,
            .is_directory = (ftt == EXT2_FT_DIR)
        };

        int8_t rc;
        sys_delete(&del, &rc);

        if (rc != 0) {
            buffer_puts("rm: cannot remove ");
            buffer_puts((char*)path);
            buffer_puts("\n");
        }
    }
}


// Built-in command: mv
void cmd_mv(struct Command *cmd) {
    if (cmd->argc < 3) {
        buffer_puts("mv: missing operand\n");
        return;
    }

    char *src = cmd->args[1];
    char *dst = cmd->args[2];

    // Find source in cwd
    uint8_t src_type = 0;
    uint32_t src_inode = find_entry_in_dir(cwd_inode, src, &src_type);
    if (src_inode == 0) {
        buffer_puts("mv: source not found\n");
        return;
    }

    // Resolve destination parent and final name
    char final_name[256];
    uint32_t dst_parent = resolve_target_path(dst, final_name, sizeof(final_name));
    if (dst_parent == 0) {
        buffer_puts("mv: invalid destination\n");
        return;
    }

    // If final_name empty --> move into dst_parent, keep original name
    if (final_name[0] == '\0') {
        // create entry in dst_parent with same name
        struct EXT2DriverRequest w = {
            .buf = NULL,
            .name = src,
            .name_len = strlenCustom(src),
            .parent_inode = dst_parent,
            .buffer_size = 0,
            .is_directory = (src_type == EXT2_FT_DIR)
        };
        int8_t rc;
        sys_write(&w, &rc);
        if (rc != 0) {
            buffer_puts("mv: cannot move into destination folder\n");
            return;
        }
        // delete old entry
        struct EXT2DriverRequest del = {
            .buf = NULL,
            .name = src,
            .name_len = strlenCustom(src),
            .parent_inode = cwd_inode,
            .buffer_size = 0,
            .is_directory = (src_type == EXT2_FT_DIR)
        };
        sys_delete(&del, &rc);
        return;
    }

    // If final_name exists in dst_parent and is a directory -> move into it using same name
    uint8_t existing_type;
    uint32_t existing = find_entry_in_dir(dst_parent, final_name, &existing_type);
    if (existing != 0 && existing_type == EXT2_FT_DIR) {
        // move into that dir
        struct EXT2DriverRequest w = {
            .buf = NULL,
            .name = src,
            .name_len = strlenCustom(src),
            .parent_inode = existing,
            .buffer_size = 0,
            .is_directory = (src_type == EXT2_FT_DIR)
        };
        int8_t rc;
        sys_write(&w, &rc);
        if (rc != 0) { buffer_puts("mv: cannot move into target folder\n"); return; }
        struct EXT2DriverRequest del = {
            .buf = NULL,
            .name = src,
            .name_len = strlenCustom(src),
            .parent_inode = cwd_inode,
            .buffer_size = 0,
            .is_directory = (src_type == EXT2_FT_DIR)
        };
        sys_delete(&del, &rc);
        return;
    }

    // Otherwise: final_name is a plain name in dst_parent -> create entry with that name, then delete old
    // but if dst_parent == cwd_inode and dst name exists -> we treat as rename-in-place if possible
    if (dst_parent == cwd_inode) {
        // try rename in-place (safe)
        // reuse rename code: load 1 block, find entry, adjust name if fits
        struct BlockBuffer dir_bl[BLOCK_COUNT];
        struct EXT2DriverRequest dir_req = {
            .buf = dir_bl,
            .name = "",
            .name_len = 0,
            .parent_inode = cwd_inode,
            .buffer_size = BLOCK_SIZE,
            .is_directory = true
        };
        int8_t rc;
        sys_read_dir(&dir_req, &rc);
        if (rc != 0) { buffer_puts("mv: cannot read directory\n"); return; }

        uint8_t *buf = (uint8_t*)dir_bl;
        uint32_t off = 0;
        while (off + 8 <= BLOCK_SIZE) {
            struct EXT2DirectoryEntry *e = (struct EXT2DirectoryEntry*)(buf + off);
            if (e->rec_len < 8) break;
            if (e->inode != 0) {
                char nm[256]; uint8_t nlen = e->name_len; 
                for (uint8_t i=0;i<nlen;i++){ nm[i]=e->name[i]; nm[nlen]=0;}
                if (strcmp(nm, src) == 0) {
                    uint16_t new_rec_len = ((8 + strlenCustom(final_name) + 3) & ~3);
                    if (new_rec_len <= e->rec_len) {
                        // fits — rename
                        e->name_len = (uint8_t)strlenCustom(final_name);
                        for (uint8_t i=0;i<e->name_len;i++) e->name[i] = final_name[i];
                        for (uint8_t i=e->name_len;i<nlen;i++) e->name[i] = 0;
                        struct EXT2DriverRequest upd = {
                            .buf = dir_bl,
                            .name = "",
                            .name_len = 0,
                            .parent_inode = cwd_inode,
                            .buffer_size = BLOCK_SIZE,
                            .is_directory = true
                        };
                        sys_write(&upd, &rc);
                        if (rc != 0) buffer_puts("mv: cannot update directory\n");
                        return;
                    } else {
                        buffer_puts("mv: name too long to rename safely\n");
                        return;
                    }
                }
            }
            off += e->rec_len;
        }
        buffer_puts("mv: source entry not found (unexpected)\n");
        return;
    }

    // dst_parent != cwd_inode: create new entry in dst_parent with final_name
    struct EXT2DriverRequest w2 = {
        .buf = NULL,
        .name = final_name,
        .name_len = strlenCustom(final_name),
        .parent_inode = dst_parent,
        .buffer_size = 0,
        .is_directory = (src_type == EXT2_FT_DIR)
    };
    int8_t rc2;
    sys_write(&w2, &rc2);
    if (rc2 != 0) {
        buffer_puts("mv: cannot create entry at destination\n");
        return;
    }
    // delete old entry
    struct EXT2DriverRequest del2 = {
        .buf = NULL,
        .name = src,
        .name_len = strlenCustom(src),
        .parent_inode = cwd_inode,
        .buffer_size = 0,
        .is_directory = (src_type == EXT2_FT_DIR)
    };
    sys_delete(&del2, &rc2);
}

// cmd_find: entry point
int32_t resolve_path_simple(const char *path, uint32_t start_inode) {
    char temp[256];
    int tpos = 0;

    uint32_t current = start_inode;

    for (int i=0; ; i++) {
        char c = path[i];

        if (c == '/' || c == '\0') {

            // skip empty segment
            if (tpos == 0) {
                if (c == 0) break;
                continue;
            }

            temp[tpos] = 0;
            tpos = 0;

            // read directory of current inode
            struct BlockBuffer dir_bl[BLOCK_COUNT];
            struct EXT2DriverRequest r = {
                .buf = dir_bl,
                .name = "",
                .name_len = 0,
                .parent_inode = current,
                .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
                .is_directory = true
            };

            int8_t ret;
            sys_read_dir(&r, &ret);
            if (ret != 0) return -1;

            uint8_t *buf = (uint8_t*)dir_bl;
            uint32_t off = 0;
            bool found = false;

            while (off + 8 <= BLOCK_SIZE * BLOCK_COUNT) {
                struct EXT2DirectoryEntry *e = (struct EXT2DirectoryEntry*)(buf + off);
                if (e->rec_len < 8) break;

                if (e->inode != 0 && e->name_len > 0) {
                    char ename[256];
                    for (int j=0; j<e->name_len; j++) ename[j] = e->name[j];
                    ename[e->name_len] = 0;

                    if (strcmp(ename, temp) == 0) {
                        current = e->inode;
                        found = true;
                        break;
                    }
                }

                off += e->rec_len;
            }

            if (!found) return -1;

            if (c == 0) break;
        }
        else {
            temp[tpos++] = c;
        }
    }

    return current;
}
void find_traverse_folder(uint32_t inode, const char *basepath) {

    struct BlockBuffer dir_bl[BLOCK_COUNT];
    struct EXT2DriverRequest req = {
        .buf = dir_bl,
        .name = "",
        .name_len = 0,
        .parent_inode = inode,
        .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
        .is_directory = true
    };

    int8_t ret;
    sys_read_dir(&req, &ret);
    if (ret != 0) return;

    uint8_t *buf = (uint8_t*)dir_bl;
    uint32_t off = 0;

    while (off + 8 <= BLOCK_SIZE * BLOCK_COUNT) {

        struct EXT2DirectoryEntry *e = (struct EXT2DirectoryEntry*)(buf + off);
        if (e->rec_len < 8) break;

        if (e->inode != 0 && e->name_len > 0) {

            char name[256];
            for (int j=0; j < e->name_len; j++)
                name[j] = e->name[j];
            name[e->name_len] = 0;

            // skip "." and ".."
            if ((name[0]=='.' && e->name_len==1) ||
                (name[0]=='.' && name[1]=='.' && e->name_len==2)) {
                off += e->rec_len;
                continue;
            }

            // Build full path: basepath/name
            char full[512];
            int pos = 0;

            // copy basepath
            for (int i=0; basepath[i] && pos < 511; i++) full[pos++] = basepath[i];

            if (pos < 511) full[pos++] = '/';

            // copy name
            for (int i=0; name[i] && pos < 511; i++) full[pos++] = name[i];

            full[pos] = 0;

            // print the item
            buffer_puts(full);
            buffer_puts("\n");

            // If directory → recurse
            if (e->file_type == EXT2_FT_DIR) {
                find_traverse_folder(e->inode, full);
            }
        }

        off += e->rec_len;
    }
}

int8_t get_path_type(const char *path, uint32_t *out_inode, uint8_t *out_ftype) {

    // Pisahkan parent dan nama
    char parent[256];
    char name[256];

    int last_slash = -1;
    int len = strlenCustom(path);

    for (int i=0; i<len; i++)
        if (path[i] == '/') last_slash = i;

    if (last_slash == -1) {
        // no slash
        strcpy(parent, ".");
        strcpy(name, path);
    } else {
        if (last_slash == 0) {
            strcpy(parent, "/");
        } else {
            memcpy(parent, path, last_slash);
            parent[last_slash] = 0;
        }
        strcpy(name, path + last_slash + 1);
    }

    // Resolve parent path → get parent inode
    uint32_t pinode;
    if (strcmp(parent, ".") == 0)
        pinode = cwd_inode;
    else {
        pinode = resolve_path_simple(parent, 2);
        if (pinode == (unsigned)-1) return -1;
    }

    // Search entry name inside parent folder
    struct BlockBuffer dir_bl[BLOCK_COUNT];
    struct EXT2DriverRequest req = {
        .buf = dir_bl,
        .name = "",
        .name_len = 0,
        .parent_inode = pinode,
        .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
        .is_directory = true
    };

    int8_t ret;
    sys_read_dir(&req, &ret);
    if (ret != 0) return -1;

    uint8_t *buf = (uint8_t*)dir_bl;
    uint32_t off = 0;

    while (off + 8 <= BLOCK_SIZE * BLOCK_COUNT) {
        struct EXT2DirectoryEntry *e = (struct EXT2DirectoryEntry*)(buf + off);
        if (e->rec_len < 8) break;

        if (e->inode != 0 && e->name_len > 0) {

            char ename[256];
            for (int j=0;j<e->name_len;j++) ename[j] = e->name[j];
            ename[e->name_len] = 0;

            if (strcmp(ename, name) == 0) {
                *out_inode = e->inode;
                *out_ftype = e->file_type;
                return 0;
            }
        }

        off += e->rec_len;
    }

    return -1; // not found
}

void print_dir_contents(uint32_t inode, const char *basepath) {
    struct BlockBuffer dir_bl[BLOCK_COUNT];
    struct EXT2DriverRequest req = {
        .buf = dir_bl,
        .name = "",
        .name_len = 0,
        .parent_inode = inode,
        .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
        .is_directory = true
    };

    int8_t ret;
    sys_read_dir(&req, &ret);
    if (ret != 0) return;

    uint8_t *buf = (uint8_t*)dir_bl;
    uint32_t off = 0;

    while (off + 8 <= BLOCK_SIZE * BLOCK_COUNT) {
        struct EXT2DirectoryEntry *e = (struct EXT2DirectoryEntry*)(buf + off);
        if (e->rec_len < 8) break;

        if (e->inode != 0 && e->name_len > 0) {
            char ename[256];
            for (int j=0; j<e->name_len; j++) ename[j] = e->name[j];
            ename[e->name_len] = 0;

            // skip . and ..
            if ((ename[0]=='.' && e->name_len==1) ||
                (ename[0]=='.' && ename[1]=='.' && e->name_len==2)) {
                off += e->rec_len;
                continue;
            }

            // print "basepath/ename"
            buffer_puts(basepath);
            buffer_puts("/");
            buffer_puts(ename);
            buffer_puts("\n");
        }

        off += e->rec_len;
    }
}

void cmd_find(struct Command *cmd) {
    if (cmd->argc < 2) {
        buffer_puts("find: missing operand\n");
        return;
    }

    const char *arg = cmd->args[1];

    uint32_t inode;
    uint8_t ftype;

    if (get_path_type(arg, &inode, &ftype) != 0) {
        buffer_puts("find: ");
        buffer_puts(arg);
        buffer_puts(": no such file or directory\n");
        return;
    }

    // print the item itself
    buffer_puts(arg);
    buffer_puts("\n");

    // If file → DONE
    if (ftype != EXT2_FT_DIR)
        return;

    // else directory → print subtree
    find_traverse_folder(inode, arg);
}



// Built-in command: grep
static bool match_with_len(const char *pat, const char *txt, uint32_t *out_len) {
    // Empty pattern -> match empty
    if (*pat == '\0') { *out_len = 0; return true; }

    // If next char is '*' => handle repetition of pat[0]
    if (pat[1] == '*') {
        char c = pat[0];
        const char *t = txt;
        uint32_t k = 0;
        // try k from 0.. as long as char matches c (or c=='.')
        while (true) {
            uint32_t rest_len = 0;
            if (match_with_len(pat + 2, t, &rest_len)) {
                *out_len = k + rest_len;
                return true;
            }
            if (*t == '\0') break;
            if (c != '.' && *t != c) break;
            t++; k++;
        }
        return false;
    }

    // If pattern starts with '$' and then end -> require end of txt
    if (pat[0] == '$' && pat[1] == '\0') {
        if (*txt == '\0') { *out_len = 0; return true; }
        return false;
    }

    // Normal char or '.'
    if (*txt != '\0' && (pat[0] == '.' || pat[0] == *txt)) {
        uint32_t rest = 0;
        if (match_with_len(pat + 1, txt + 1, &rest)) {
            *out_len = 1 + rest;
            return true;
        }
    }

    return false;
}

static bool regex_search_first(const char *pattern, const char *line, uint32_t *start_idx, uint32_t *match_len) {
    if (!pattern || !line) return false;

    bool anchor_start = (pattern[0] == '^');
    // check anchor end
    size_t plen = strlenCustom((char*)pattern);
    bool anchor_end = (plen > 0 && pattern[plen - 1] == '$');

    // Determine core pattern (without anchors)
    const char *core = pattern;
    char core_buf[256];
    // copy pattern into core_buf excluding anchors for safe processing
    size_t i = 0;
    if (anchor_start) i = 1;
    size_t j = 0;
    for (; i < plen; ++i) {
        if (pattern[i] == '$' && i == plen - 1) break;
        if (j + 1 < sizeof(core_buf)) core_buf[j++] = pattern[i];
    }
    core_buf[j] = '\0';
    core = core_buf;

    // If anchor_start: only try at pos = 0
    if (anchor_start) {
        uint32_t len = 0;
        if (!match_with_len(core, line, &len)) return false;
        // if anchor_end requested, ensure match consumes entire line
        if (anchor_end) {
            if (line[len] != '\0') return false;
        }
        *start_idx = 0;
        *match_len = len;
        return true;
    }

    // Else try every possible start position
    for (uint32_t pos = 0; ; ++pos) {
        const char *t = line + pos;
        if (*t == '\0') break;
        uint32_t len = 0;
        if (match_with_len(core, t, &len)) {
            // if anchor_end required, ensure match reaches line end
            if (anchor_end) {
                if (t[len] != '\0') {
                    // not match end, keep searching
                    ;
                } else {
                    *start_idx = pos;
                    *match_len = len;
                    return true;
                }
            } else {
                *start_idx = pos;
                *match_len = len;
                return true;
            }
        }
    }

    // Special case: allow empty-line match for pattern like ".*" or "$"
    // Try matching at end of line
    uint32_t len = 0;
    if (match_with_len(core, line + strlenCustom((char*)line), &len)) {
        // anchor_end will be satisfied if required
        if (anchor_end) {
            if (line[strlenCustom((char*)line)] != '\0') {
                // not end
            } else {
                *start_idx = strlenCustom((char*)line);
                *match_len = len;
                return true;
            }
        } else {
            *start_idx = strlenCustom((char*)line);
            *match_len = len;
            return true;
        }
    }

    return false;
}

static void print_line_with_regex_highlight(const char *line, uint32_t start, uint32_t len) {
    const uint32_t normal_color = 0x0F;
    const uint32_t hl_color = 0x0C; // red highlight

    uint32_t i = 0;
    uint32_t l = strlenCustom((char*)line);
    while (i < l) {
        if (i == start && len > 0) {
            // print highlighted span
            sys_puts((char*)(line + i), len, hl_color);
            i += len;
        } else {
            // print single char
            sys_putchar(line[i], normal_color);
            i++;
        }
    }
    sys_puts("\n", 1, normal_color);
}


void cmd_grep(struct Command *cmd, const char *input) {
    if ((cmd == NULL) || (cmd->argc < 2 && (input == NULL || input[0] == '\0'))) {
        buffer_puts("grep: missing pattern\n");
        return;
    }

    const char *pattern = cmd->args[1];
    if (!pattern || pattern[0] == '\0') {
        buffer_puts("grep: empty pattern\n");
        return;
    }

    // Source buffer pointer
    char local_buf[BLOCK_SIZE * BLOCK_COUNT + 1];
    const char *source = NULL;

    if (cmd->argc >= 3) {
        // read file from cwd
        char *filename = cmd->args[2];
        uint8_t ftype;
        uint32_t finode = find_entry_in_dir(cwd_inode, filename, &ftype);
        if (finode == 0 || ftype != EXT2_FT_REG_FILE) {
            buffer_puts("grep: file not found\n");
            return;
        }

        struct BlockBuffer fb[BLOCK_COUNT];
        struct EXT2DriverRequest rr = {
            .buf = fb,
            .name = filename,
            .name_len = strlenCustom(filename),
            .parent_inode = cwd_inode,
            .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
            .is_directory = false
        };
        int8_t rc;
        sys_read(&rr, &rc);
        if (rc != 0) {
            buffer_puts("grep: cannot read file\n");
            return;
        }

        // copy to local_buf and ensure null-terminated
        size_t copy_len = BLOCK_SIZE * BLOCK_COUNT;
        memcpy(local_buf, fb, copy_len);
        local_buf[copy_len] = '\0';
        source = local_buf;
    } else if (input != NULL && input[0] != '\0') {
        source = input;
    } else {
        buffer_puts("grep: no input\n");
        return;
    }

    // iterate lines
    const char *p = source;
    const char *line_start = p;
    char linebuf[1024];
    while (*p) {
        if (*p == '\n' || *(p+1) == '\0') {
            size_t len = (size_t)(((*p == '\n') ? p : (p+1)) - line_start);
            size_t clen = (len < sizeof(linebuf)-1) ? len : sizeof(linebuf)-1;
            for (size_t k = 0; k < clen; ++k) linebuf[k] = line_start[k];
            linebuf[clen] = '\0';

            uint32_t start_idx = 0, match_len = 0;
            if (regex_search_first(pattern, linebuf, &start_idx, &match_len)) {
                print_line_with_regex_highlight(linebuf, start_idx, match_len);
            }

            if (*p == '\n') { p++; line_start = p; } else break;
        } else {
            p++;
        }
    }
}

// Built-in command: touch - create empty file
void cmd_touch(struct Command *cmd) {
    if (cmd->argc < 2) {
        buffer_puts("touch: missing operand\n");
        return;
    }

    const char *path = cmd->args[1];

    uint32_t parent, target;
    uint8_t ft;
    char name[256];

    if (resolve_path(path, cwd_inode, &parent, &target, name, &ft) != 0) {
        buffer_puts("touch: cannot create '");
        buffer_puts((char*)path);
        buffer_puts("'\n");
        return;
    }

    if (target != 0) {
        return;
    }

    char empty[1] = {0};

    struct EXT2DriverRequest w = {
        .buf = empty,
        .name = name,
        .name_len = strlenCustom(name),
        .parent_inode = parent,
        .buffer_size = 1,
        .is_directory = false
    };

    int8_t rc;
    sys_write(&w, &rc);
    if (rc != 0) {
        buffer_puts("touch: cannot create file\n");
    }
}

// Built-in command: echo - write text to file or screen
void cmd_echo(struct Command *cmd) {
    if (cmd->argc < 2) {
        buffer_puts("\n");
        return;
    }

    bool overwrite = false;
    bool append = false;
    char *filepath = NULL;
    int text_end = cmd->argc;

    // Detect > or >>
    for (int i = 1; i < cmd->argc; i++) {
        if (strcmp(cmd->args[i], ">>") == 0 && i + 1 < cmd->argc) {
            append = true;
            filepath = cmd->args[i + 1];
            text_end = i;
            break;
        }
        if (strcmp(cmd->args[i], ">") == 0 && i + 1 < cmd->argc) {
            overwrite = true;
            filepath = cmd->args[i + 1];
            text_end = i;
            break;
        }
    }

    // Build text buffer
    char new_text[2048];
    int pos = 0;

    for (int i = 1; i < text_end; i++) {
        char *word = cmd->args[i];

        // Strip quotes
        if (word[0] == '"' || word[0] == '\'') word++;

        while (*word && pos < 2047) {
            if (*word == '"' || *word == '\'') {
                word++;
                continue;
            }
            new_text[pos++] = *word++;
        }

        if (i < text_end - 1 && pos < 2047)
            new_text[pos++] = ' ';
    }

    new_text[pos++] = '\n';
    new_text[pos] = '\0';

    // If no redirection, print normally
    if (!overwrite && !append) {
        buffer_puts(new_text);
        return;
    }

    // Path parser is needed
    if (filepath == NULL) {
        buffer_puts("echo: invalid target\n");
        return;
    }

    uint32_t parent_inode = 0;
    uint32_t target_inode = 0;
    char fname[256];
    uint8_t ftype;

    // Use path parser (strict mode B)
    int r = resolve_path(filepath, cwd_inode, &parent_inode, &target_inode, fname, &ftype);

    if (r == 1 || r == 2 || r == 3) {
        buffer_puts("echo: no such directory\n");
        return;
    }

    // fname must be valid
    if (!validate_filename(fname)) {
        buffer_puts("echo: invalid filename\n");
        return;
    }

    // --- Handle APPEND ---
    if (append) {
        int8_t rc;

        if (target_inode == 0) {
            // File does not exist → create new
            struct EXT2DriverRequest w = {
                .buf = new_text,
                .name = fname,
                .name_len = strlenCustom(fname),
                .parent_inode = parent_inode,
                .buffer_size = pos,
                .is_directory = false
            };
            sys_write(&w, &rc);
            if (rc != 0) {
                buffer_puts("echo: cannot write (error ");
                buffer_put_uint_dec(rc);
                buffer_puts(")\n");
            }
            return;
        }

        // Existing file → read old content
        char old_buf[4096];
        memset(old_buf, 0, sizeof(old_buf));

        struct EXT2DriverRequest rd = {
            .buf = old_buf,
            .name = fname,
            .name_len = strlenCustom(fname),
            .parent_inode = parent_inode,
            .buffer_size = sizeof(old_buf),
            .is_directory = false
        };

        sys_read(&rd, &rc);
        if (rc != 0) {
            buffer_puts("echo: cannot read old file\n");
            return;
        }

        // Combine
        uint32_t old_len = strlenCustom(old_buf);
        if (old_len + pos >= sizeof(old_buf)) {
            buffer_puts("echo: file too large for append\n");
            return;
        }

        memcpy(old_buf + old_len, new_text, pos + 1);
        uint32_t total = old_len + pos;

        // Delete old version
        struct EXT2DriverRequest del = {
            .buf = NULL,
            .name = fname,
            .name_len = strlenCustom(fname),
            .parent_inode = parent_inode,
            .buffer_size = 0,
            .is_directory = false
        };
        sys_delete(&del, &rc);

        // Write new combined
        struct EXT2DriverRequest wr = {
            .buf = old_buf,
            .name = fname,
            .name_len = strlenCustom(fname),
            .parent_inode = parent_inode,
            .buffer_size = total,
            .is_directory = false
        };

        sys_write(&wr, &rc);
        if (rc != 0) {
            buffer_puts("echo: cannot append (error ");
            buffer_put_uint_dec(rc);
            buffer_puts(")\n");
        }

        return;
    }

    // --- Handle OVERWRITE ---
    if (overwrite) {
        int8_t rc;

        // If exists → delete
        if (target_inode != 0) {
            struct EXT2DriverRequest del = {
                .buf = NULL,
                .name = fname,
                .name_len = strlenCustom(fname),
                .parent_inode = parent_inode,
                .buffer_size = 0,
                .is_directory = false
            };
            sys_delete(&del, &rc);
        }

        // Write new content
        struct EXT2DriverRequest w = {
            .buf = new_text,
            .name = fname,
            .name_len = strlenCustom(fname),
            .parent_inode = parent_inode,
            .buffer_size = pos,
            .is_directory = false
        };

        sys_write(&w, &rc);
        if (rc != 0) {
            buffer_puts("echo: cannot write file (error ");
            buffer_put_uint_dec(rc);
            buffer_puts(")\n");
        }

        return;
    }
}

void cmd_clear(struct Command *cmd) {
    (void)cmd;
    sys_clear_screen();
}

// Load ascii frames stored in a single file in cwd, separated by line "--FRAME--\n"
// Returns 0 on success, non-zero on failure. Caller must free frames via free_ascii_frames.
int load_ascii_frames_from_file(const char *basename, char ***out_frames, int *out_count) {
    if (!basename || !out_frames || !out_count) return -1;

    // Read file blocks same as cmd_cat
    struct BlockBuffer buf[BLOCK_COUNT];
    struct EXT2DriverRequest r = {
        .buf = buf,
        .name = (char*)basename,
        .name_len = strlenCustom(basename),
        .parent_inode = cwd_inode,
        .buffer_size = BLOCK_SIZE * BLOCK_COUNT,
        .is_directory = false
    };
    int8_t rc;
    sys_read(&r, &rc);
    if (rc != 0) return rc;

    // Copy to contiguous buffer (ensure null termination)
    uint32_t total = BLOCK_SIZE * BLOCK_COUNT;
    char *big = malloc(total + 1);
    if (!big) return -1;
    memset(big, 0, total + 1);
    memcpy(big, (char*)buf, total);

    // Count frames by scanning delimiter
    const char *delim = "\n--FRAME--\n";
    int frames_alloc = 256;
    char **frames = malloc(sizeof(char*) * frames_alloc);
    int fcount = 0;

    char *p = big;
    char *start = p;
    while (*p) {
        char *pos = strstr(p, delim);
        if (!pos) {
            // last frame (or only frame)
            // trim trailing nulls
            size_t len = strlen(start);
            char *fr = malloc(len + 1);
            if (!fr) break;
            memcpy(fr, start, len + 1);
            if (fcount >= frames_alloc) {
                frames_alloc *= 2;
                frames = realloc(frames, sizeof(char*) * frames_alloc);
            }
            frames[fcount++] = fr;
            break;
        } else {
            size_t len = pos - start;
            char *fr = malloc(len + 1);
            if (!fr) break;
            memcpy(fr, start, len);
            fr[len] = '\0';
            if (fcount >= frames_alloc) {
                frames_alloc *= 2;
                frames = realloc(frames, sizeof(char*) * frames_alloc);
            }
            frames[fcount++] = fr;
            p = pos + strlen(delim);
            start = p;
        }
    }

    free(big);

    *out_frames = frames;
    *out_count = fcount;
    return 0;
}

void free_ascii_frames(char **frames, int count) {
    if (!frames) return;
    for (int i = 0; i < count; i++) {
        if (frames[i]) free(frames[i]);
    }
    free(frames);
}

void play_ascii_frames(char **frames, int count, int fps) {
    if (!frames || count <= 0) return;
    // compute busy-wait delay loop count (kalibrasi empiris)
    // Anda mungkin mengganti busy loop ini jika ada syscall sleep
    uint32_t delay_loops = 400000; // kurangi/tingkatkan sesuai kecepatan emulator

    uint32_t ms_per_frame = (fps > 0) ? (1000 / fps) : 83;
    // crude loop: number of busy iterations proportional to ms_per_frame
    uint32_t loop_for_ms = delay_loops * (ms_per_frame / 16 + 1);

    for (int i = 0; i < count; i++) {
        sys_clear_screen();
        // draw at (0,0)
        sys_move_cursor(0, 0);
        char *f = frames[i];
        // send frame via sys_puts in chunks if needed
        sys_puts(f, strlenCustom(f), 0x0F);
        // busy wait
        for (volatile uint32_t t = 0; t < loop_for_ms; t++) { __asm__ volatile(""); }
    }
}

void execute_command(struct Command *cmd, const char *input) {
    if (cmd->argc == 0) return;
    
    const char *name = cmd->args[0];
    
    if (strcmp(name, "cd") == 0) {
        cmd_cd(cmd);
    } else if (strcmp(name, "ls") == 0) {
        cmd_ls(cmd);
    } else if (strcmp(name, "mkdir") == 0) {
        cmd_mkdir(cmd);
    } else if (strcmp(name, "touch") == 0) {
        cmd_touch(cmd);
    } else if (strcmp(name, "echo") == 0) {
        cmd_echo(cmd);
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
        cmd_clear(cmd);
    } else if (strcmp(name, "exec") == 0) {
        cmd_exec(cmd);
    } else if (strcmp(name, "ps") == 0) {
        cmd_ps(cmd);
    } else if (strcmp(name, "kill") == 0) {
        cmd_kill(cmd);
    } else if (strcmp(name, "bad apple") == 0) {
        if (cmd->argc >= 2 && strcmp(cmd->args[1], "apple") == 0) {
            char **frames = NULL;
            int count = 0;
            int r = load_ascii_frames_from_file("bad_apple.txt", &frames, &count);
            if (r != 0 || count == 0) {
                buffer_puts("bad apple: cannot load frames (make sure other/bad_apple.txt exists)\n");
            } else {
                // optional: parse optional fps flag
                int fps = 12;
                if (cmd->argc >= 4 && strcmp(cmd->args[2], "--fps") == 0) {
                    fps = string_to_int(cmd->args[3]);
                    if (fps <= 0) fps = 12;
                }
                play_ascii_frames(frames, count, fps);
                free_ascii_frames(frames, count);
            }
        } else {
            buffer_puts("Usage: bad apple\n");
        }
    } else if (strcmp(name, "help") == 0) {
        buffer_puts("Available commands:\n");
        buffer_puts("  cd <dir>             - Change directory\n");
        buffer_puts("  ls                   - List directory contents\n");
        buffer_puts("  mkdir <dir>          - Create directory\n");
        buffer_puts("  touch <file>         - Create empty file\n");
        buffer_puts("  echo <text> > <file> - Print text or write to file\n");
        buffer_puts("  cat <file>           - Display file contents\n");
        buffer_puts("  cp <src> <dst>       - Copy file\n");
        buffer_puts("  rm <file>            - Remove file\n");
        buffer_puts("  mv <src> <dst>       - Move/rename file\n");
        buffer_puts("  find <name>          - Find file/directory\n");
        buffer_puts("  grep <pattern>       - Search for pattern\n");
        buffer_puts("  exec <program>       - Execute a program\n");
        buffer_puts("  ps                   - List running processes\n");
        buffer_puts("  kill <pid>           - Terminate a process\n");
        buffer_puts("  bad apple            - Play Bad Apple in ASCII\n");        buffer_puts("  clear                - Clear screen\n");
        buffer_puts("  help                 - Show this help\n");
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
    sys_move_cursor(0,0);
    
    // Show splash screen
    show_splash();
    
    // Main REPL loop
    struct Token tokens[MAX_TOKENS];
    struct Command commands[MAX_COMMANDS];
    
    while (true) {
        // Clear buffers
        memset(input_buffer, 0, MAX_INPUT_LENGTH);
        buffer_clear();
        sys_puts("OS1987@OS-IF2130", 17, 0x0A);
        
        // Print prompt with current working directory
        print_prompt();
        
        // Read input line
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