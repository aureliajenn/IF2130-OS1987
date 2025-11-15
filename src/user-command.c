#include "header/shell/user-command.h"
#include "header/shell/user-shell.h"
#include "header/stdlib/string.h"

void syscall_user(uint32_t eax, uint32_t ebx, uint32_t ecx, uint32_t edx) {
    __asm__ volatile("mov %0, %%ebx" : : "r"(ebx));
    __asm__ volatile("mov %0, %%ecx" : : "r"(ecx));
    __asm__ volatile("mov %0, %%edx" : : "r"(edx));
    __asm__ volatile("mov %0, %%eax" : : "r"(eax));
    __asm__ volatile("int $0x30");
}

void cat(char *arg, uint32_t curr_dir_inode){
        
        if(arg == NULL){
                puts("cat: Invalid Argument", BIOS_RED); 
                putchar('\n', BIOS_WHITE);
                puts("cat: cat <file_name>", BIOS_LIGHT_BLUE);
                putchar('\n', BIOS_WHITE);
                return;
        }

        uint32_t arg_len = strlen(arg);
        char entry_name[256];
        memcpy(entry_name,arg,arg_len);
        entry_name[arg_len] = '\0';

        struct BlockBuffer buf[MAX_BB_SIZE];
        memset(&buf,0x0,sizeof(buf));

        struct EXT2DriverRequest request = {
                .buf = &buf,
                .buffer_size = sizeof(buf),
                .name = entry_name,
                .name_len = arg_len,
                .parent_inode = curr_dir_inode,
                .is_directory = false,
        };

        int8_t retcode;

        syscall_user(READ,(uint32_t)&request,(uint32_t)&retcode,0x0);

        if(retcode == 0){
                *((char*)&buf + sizeof(buf)) = '\0';
                puts((char*)buf,BIOS_LIGHT_RED);
        }
        else if(retcode == 1){
                puts("cat: ", BIOS_RED); 
                puts(arg, BIOS_RED);
                puts(": is an invalid file type", BIOS_RED);
        }
        else if(retcode == 2){
                puts("cat: ", BIOS_RED); 
                puts(arg, BIOS_RED);
                puts(": file size too large", BIOS_RED);
        }
        else if(retcode == 3 || retcode == 4){
                puts("cat: ", BIOS_RED); 
                puts(arg, BIOS_RED);
                puts(": file not found", BIOS_RED);
        }
        putchar('\n', BIOS_WHITE);
}

void cd(char* arg, uint32_t* curr_inode, uint32_t* parent_inode){
    if(arg == NULL || strlen(arg) == 0) {
        puts("cd: usage: cd <directory>\n", BIOS_RED);
        return;
    }

    char path_copy[256];
    memset(path_copy, 0, sizeof(path_copy));
    memcpy(path_copy, arg, strlen(arg));
    
    // split path based on "/" n navigate each one
    char* token = path_copy;
    char* next_slash;
    
    uint32_t temp_curr_inode = *curr_inode;
    uint32_t temp_parent_inode = *parent_inode;
    
    while(token != NULL && *token != '\0') {
        next_slash = token;
        while(*next_slash != '\0' && *next_slash != '/') {
            next_slash++;
        }
        
        char saved_char = *next_slash;
        *next_slash = '\0';
        
        if(strlen(token) == 0) {
            *next_slash = saved_char;
            if(saved_char == '/') {
                token = next_slash + 1;
            } else {
                break;
            }
            continue;
        }
        
        struct BlockBuffer dir_entries[MAX_BB_SIZE];
        memset(&dir_entries, 0x0, sizeof(dir_entries));

        struct EXT2DriverRequest dir_req = {
            .buf = &dir_entries,
            .buffer_size = sizeof(dir_entries),
            .is_directory = true,
            .name = token,
            .name_len = strlen(token),
            .parent_inode = temp_curr_inode
        };

        int8_t retcode;
        syscall_user(READ_DIRECTORY, (uint32_t)&dir_req, (uint32_t)&retcode, 0x0);

        if(retcode == 1){
            puts("cd: ", BIOS_RED);
            puts(token, BIOS_RED);
            puts(": is not a directory\n", BIOS_RED);
            return;
        }
        else if(retcode == 2){
            puts("cd: ", BIOS_RED);
            puts(token, BIOS_RED);
            puts(": directory not found\n", BIOS_RED);
            return;
        }
        else if(retcode == 3 || retcode == 4){
            puts("cd: parent folder invalid\n", BIOS_RED);
            return;
        }
        else if(retcode == -1){
            puts("cd: directory table may be too large, use <insert alternative> instead\n", BIOS_RED);
            return;
        }

        uint8_t* dir_req_walker = (uint8_t*)&dir_entries;
        struct EXT2DirectoryEntry* entry;
        
        uint8_t to_find = '.';
        char* parent_to_find = "..";
        
        bool found_current = false;
        bool found_parent = false;
        
        while (dir_req_walker < (uint8_t*)&dir_entries + sizeof(dir_entries)) {
            entry = (struct EXT2DirectoryEntry*)dir_req_walker;
            
            if(entry->inode == 0 || entry->rec_len == 0) break;
            
            if(entry->name_len == 2 && memcmp(entry->name, parent_to_find, 2) == 0){
                temp_parent_inode = entry->inode;
                found_parent = true;
            }
            else if(entry->name_len == 1 && memcmp(entry->name, &to_find, 1) == 0){
                temp_curr_inode = entry->inode;
                found_current = true;
            }
            
            if(found_current && found_parent) break;
            
            dir_req_walker += entry->rec_len;
        }
        
        if(!found_current) {
            puts("cd: error parsing directory structure\n", BIOS_RED);
            return;
        }
        
        *next_slash = saved_char;
        
        if(saved_char == '/') {
            token = next_slash + 1;
        } else {
            break;
        }
    }
    
    *curr_inode = temp_curr_inode;
    *parent_inode = temp_parent_inode;
}

void cp(char* arg1, char* arg2, uint32_t curr_dir_inode){
    if(arg1 == NULL || arg2 == NULL) {
        puts("cp: usage: cp <source> <destination>\n", BIOS_RED);
        return;
    }
    
    struct BlockBuffer check_dir[MAX_BB_SIZE];
    memset(&check_dir, 0x0, sizeof(check_dir));
    
    struct EXT2DriverRequest check_dir_req = {
        .buf = &check_dir,
        .buffer_size = sizeof(check_dir),
        .is_directory = true,
        .name = arg1,
        .name_len = strlen(arg1),
        .parent_inode = curr_dir_inode
    };
    
    int8_t dir_check_result;
    syscall_user(READ_DIRECTORY, (uint32_t)&check_dir_req, (uint32_t)&dir_check_result, 0x0);
    
    bool source_is_directory = (dir_check_result == 0);
    
    if(source_is_directory) {
        puts("cp: copying directory\n", BIOS_YELLOW);
        cp_directory(arg1, arg2, curr_dir_inode);
    } else {
        puts("cp: copying file\n", BIOS_YELLOW);
        cp_file(arg1, arg2, curr_dir_inode);
    }
}

void cp_file(char* arg1, char* arg2, uint32_t curr_dir_inode) {
    struct BlockBuffer data[MAX_BB_SIZE];
    memset(&data, 0x0, sizeof(data));

    struct EXT2DriverRequest data_req = {
        .buf = &data,
        .buffer_size = sizeof(data),
        .is_directory = false,
        .name = arg1,
        .name_len = strlen(arg1),
        .parent_inode = curr_dir_inode
    };

    int8_t retcode1;
    syscall_user(READ, (uint32_t)&data_req, (uint32_t)&retcode1, 0x0);

    if(retcode1 == 1){
        puts("cp: arg1 is not a file \n", BIOS_RED);
        return;
    }
    else if(retcode1 == 2){
        puts("cp: arg1 is too large to be copied \n", BIOS_RED);
        return;
    }
    else if(retcode1 == 3){
        puts("cp: arg1 is not found \n", BIOS_RED);
        return;
    }
    else if(retcode1 == 4){
        puts("cp: are you even in a parent folder\n", BIOS_RED);
        return;
    }

    struct BlockBuffer dir_entries[MAX_BB_SIZE];
    memset(&dir_entries, 0x0, sizeof(dir_entries));

    struct EXT2DriverRequest dir_req = {
        .buf = &dir_entries,
        .buffer_size = sizeof(dir_entries),
        .is_directory = true,
        .name = arg2,
        .name_len = strlen(arg2),
        .parent_inode = curr_dir_inode
    };

    int8_t retcode2;
    syscall_user(READ_DIRECTORY, (uint32_t)&dir_req, (uint32_t)&retcode2, 0x0);

    if(retcode2 == 1 || retcode2 == 2){
        data_req.name = arg2;
        data_req.name_len = strlen(arg2);
        data_req.parent_inode = curr_dir_inode;
    }
    else if(retcode2 == 3 || retcode2 == 4){
        puts("cp: arg2 parent folder invalid \n", BIOS_RED);
        return;
    }
    else if(retcode2 == -1){
        puts("cp: arg2 directory table may be too large\n", BIOS_RED);
        return;
    }
    else if(retcode2 == 0) {
        uint8_t* dir_req_walker = (uint8_t*)&dir_entries;
        struct EXT2DirectoryEntry* entry = (struct EXT2DirectoryEntry*) dir_req_walker;
        uint8_t to_find = '.';
        uint32_t temp_inode = 0;

        while (entry->inode != 0) {       
            entry = (struct EXT2DirectoryEntry*) dir_req_walker;
            if(memcmp(entry->name, &to_find, 1) == 0){
                temp_inode = entry->inode; 
                break;
            }
            dir_req_walker += entry->rec_len;
        }
        data_req.parent_inode = temp_inode;
        data_req.name = arg1;  
        data_req.name_len = strlen(arg1);
    }

    int8_t retcode3;
    syscall_user(WRITE, (uint32_t)&data_req, (uint32_t)&retcode3, 0x0);

    if(retcode3 == 1){
        puts("cp: file already exists \n", BIOS_RED);
        return;
    }
    else if(retcode3 == 2){
        puts("cp: invalid parent directory \n", BIOS_RED);
        return;
    }
    else if(retcode3 == 0){
        puts("cp: file copied successfully\n", BIOS_LIGHT_MAGENTA);
    }
    else {
        puts("cp: unknown error\n", BIOS_RED);
    }
}

void cp_directory(char* arg1, char* arg2, uint32_t curr_dir_inode) {
    struct EXT2DriverRequest new_dir_req = {
        .buf = (uint8_t*)0x0,
        .buffer_size = 0x0,
        .is_directory = true,
        .name = arg2,
        .name_len = strlen(arg2),
        .parent_inode = curr_dir_inode
    };

    int8_t create_result;
    syscall_user(WRITE, (uint32_t)&new_dir_req, (uint32_t)&create_result, 0x0);
    
    if(create_result == 1) {
        puts("cp: destination directory already exists\n", BIOS_YELLOW);
    } else if(create_result != 0) {
        puts("cp: failed to create destination directory\n", BIOS_RED);
        return;
    }

    struct BlockBuffer source_entries[MAX_BB_SIZE];
    memset(&source_entries, 0x0, sizeof(source_entries));

    char dot = '.';
    struct EXT2DriverRequest source_req = {
        .buf = &source_entries,
        .buffer_size = sizeof(source_entries),
        .is_directory = true,
        .name = &dot,
        .name_len = 1,
        .parent_inode = curr_dir_inode
    };

    int8_t source_result;
    syscall_user(READ_DIRECTORY, (uint32_t)&source_req, (uint32_t)&source_result, 0x0);
    
    if(source_result != 0) {
        puts("cp: failed to read current directory\n", BIOS_RED);
        return;
    }

    uint32_t source_inode = 0;
    uint32_t dest_inode = 0;
    uint8_t* walker_ptr = (uint8_t*)source_entries;
    
    while(walker_ptr < (uint8_t*)source_entries + sizeof(source_entries)) {
        struct EXT2DirectoryEntry* entry_ptr = (struct EXT2DirectoryEntry*)walker_ptr;
        
        if(entry_ptr->inode == 0 || entry_ptr->rec_len == 0) break;
        
        char entry_name[256];
        memset(entry_name, 0, sizeof(entry_name));
        memcpy(entry_name, entry_ptr->name, entry_ptr->name_len);
        
        if(entry_ptr->name_len == strlen(arg1) && 
           memcmp(entry_ptr->name, arg1, entry_ptr->name_len) == 0) {
            source_inode = entry_ptr->inode;
        }
        
        if(entry_ptr->name_len == strlen(arg2) && 
           memcmp(entry_ptr->name, arg2, entry_ptr->name_len) == 0) {
            dest_inode = entry_ptr->inode;
        }
        
        walker_ptr += entry_ptr->rec_len;
    }

    if(source_inode == 0) {
        puts("cp: source directory not found\n", BIOS_RED);
        return;
    }

    if(dest_inode == 0) {
        puts("cp: destination directory not found after creation\n", BIOS_RED);
        return;
    }

    cp_directory_contents(source_inode, dest_inode);
    puts("cp: directory copied successfully\n", BIOS_LIGHT_MAGENTA);
}

void cp_directory_contents(uint32_t source_inode, uint32_t dest_inode) {
    struct BlockBuffer dir_contents[MAX_BB_SIZE];
    memset(&dir_contents, 0x0, sizeof(dir_contents));

    char dot = '.';
    struct EXT2DriverRequest content_req = {
        .buf = &dir_contents,
        .buffer_size = sizeof(dir_contents),
        .is_directory = true,
        .name = &dot,
        .name_len = 1,
        .parent_inode = source_inode
    };

    int8_t content_result;
    syscall_user(READ_DIRECTORY, (uint32_t)&content_req, (uint32_t)&content_result, 0x0);
    
    if(content_result != 0) return;

    uint8_t* walker_ptr = (uint8_t*)dir_contents;

    while(walker_ptr < (uint8_t*)dir_contents + sizeof(dir_contents)) {
        struct EXT2DirectoryEntry* entry_ptr = (struct EXT2DirectoryEntry*)walker_ptr;
        
        if(entry_ptr->inode == 0 || entry_ptr->rec_len == 0) break;
        
        // Skip . and .. entries
        if((entry_ptr->name_len == 1 && entry_ptr->name[0] == '.') ||
           (entry_ptr->name_len == 2 && entry_ptr->name[0] == '.' && entry_ptr->name[1] == '.')) {
            walker_ptr += entry_ptr->rec_len;
            continue;
        }

        char entry_name[256];
        memset(entry_name, 0, sizeof(entry_name));
        memcpy(entry_name, entry_ptr->name, entry_ptr->name_len);

        if(entry_ptr->file_type == EXT2_FT_DIR) {
            puts("cp: copying subdirectory ", BIOS_CYAN);
            puts(entry_name, BIOS_CYAN);
            putchar('\n', BIOS_WHITE);
            cp_directory(entry_name, entry_name, dest_inode);
        } else if(entry_ptr->file_type == EXT2_FT_REG_FILE) {
            puts("cp: copying file ", BIOS_CYAN);
            puts(entry_name, BIOS_CYAN);
            putchar('\n', BIOS_WHITE);
            cp_file(entry_name, entry_name, dest_inode);
        }

        walker_ptr += entry_ptr->rec_len;
    }
}

void ls(uint32_t curr_inode){
        
        struct BlockBuffer dir_entries[MAX_BB_SIZE];
        memset(&dir_entries,0x0,sizeof(dir_entries));

        char root_dir = '.';

        struct EXT2DriverRequest dir_req = {
                .buf = &dir_entries,
                .buffer_size = sizeof(dir_entries),
                .is_directory = true,
                .name = &root_dir,
                .name_len = 1,
                .parent_inode = curr_inode
        };

        int8_t retcode;

        syscall_user(READ_DIRECTORY,(uint32_t)&dir_req,(uint32_t)&retcode,0x0);

        if(retcode == 1){
                puts("ls: is not a directory (?)\n", BIOS_RED);
                return;
        }
        else if(retcode == 2){
                puts("ls: directory not found (?)\n", BIOS_RED);
                return;
        }
        else if(retcode == 3 || retcode == 4){
                puts("ls: parent folder invalid (?)\n", BIOS_RED);
                return;
        }
        else if(retcode == -1){
                puts("ls: directory table may be too large, use <insert alternative> instead\n", BIOS_RED);
                return;
        }

        uint8_t* dir_req_walker = (uint8_t*)&dir_entries;

        struct EXT2DirectoryEntry* entry = (struct EXT2DirectoryEntry*) dir_req_walker;
        
        char entry_name[255];

        while (entry->inode != 0)
        {       
                entry = (struct EXT2DirectoryEntry*) dir_req_walker;

                uint8_t color = 0;
                if(entry->file_type ==  EXT2_FT_DIR){
                        color = BIOS_LIGHT_CYAN;
                }
                else if(entry->file_type == EXT2_FT_REG_FILE){
                        color = BIOS_LIGHT_MAGENTA;
                }
                else{
                        color = BIOS_WHITE;
                }
                memset(entry_name,0x0,sizeof(entry_name));
                memcpy(entry_name,entry->name,entry->name_len);
                puts(entry_name,color);
                puts(" ",color);

                dir_req_walker+=entry->rec_len;

        }

        putchar('\n',BIOS_WHITE);
};

void mkdir(char* arg, uint32_t curr_dir_inode){
    if(arg == NULL || strlen(arg) == 0) {
        puts("mkdir: usage: mkdir <directory>\n", BIOS_RED);
        return;
    }

    if (countWords(arg) != 1) {
        puts("mkdir: you can only make one folder at a time.\n", BIOS_RED);
        puts("usage: mkdir <directory>\n", BIOS_RED);
        return;
    }

    char path_copy[256];
    memset(path_copy, 0, sizeof(path_copy));
    memcpy(path_copy, arg, strlen(arg));
    
    char* token = path_copy;
    char* next_slash;
    
    uint32_t current_parent_inode = curr_dir_inode;
    
    while(token != NULL && *token != '\0') {
        next_slash = token;
        while(*next_slash != '\0' && *next_slash != '/') {
            next_slash++;
        }
        
        char saved_char = *next_slash;
        *next_slash = '\0';
        
        if(strlen(token) == 0) {
            *next_slash = saved_char;
            if(saved_char == '/') {
                token = next_slash + 1;
            } else {
                break;
            }
            continue;
        }
        
        struct EXT2DriverRequest new_dir = {
            .buf = (uint8_t*)0x0,
            .buffer_size = 0x0,
            .is_directory = true,
            .name = token,
            .name_len = strlen(token),
            .parent_inode = current_parent_inode
        };

        int8_t retcode;
        syscall_user(WRITE, (uint32_t)&new_dir, (uint32_t)&retcode, 0x0);
        
        if (retcode == 1) {
            puts("mkdir: ", BIOS_YELLOW);
            puts(token, BIOS_YELLOW);
            puts(": directory already exists\n", BIOS_YELLOW);
        } else if (retcode == 0) {
            puts("mkdir: ", BIOS_GREEN);
            puts(token, BIOS_GREEN);
            puts(": directory created successfully\n", BIOS_GREEN);
        } else {
            puts("mkdir: failed to create directory ", BIOS_RED);
            puts(token, BIOS_RED);
            putchar('\n', BIOS_RED);
            return;
        }
        
        struct BlockBuffer dir_entries[MAX_BB_SIZE];
        memset(&dir_entries, 0x0, sizeof(dir_entries));

        struct EXT2DriverRequest read_req = {
            .buf = &dir_entries,
            .buffer_size = sizeof(dir_entries),
            .is_directory = true,
            .name = token,
            .name_len = strlen(token),
            .parent_inode = current_parent_inode
        };

        int8_t read_retcode;
        syscall_user(READ_DIRECTORY, (uint32_t)&read_req, (uint32_t)&read_retcode, 0x0);
        
        if(read_retcode != 0) {
            puts("mkdir: error accessing created directory ", BIOS_RED);
            puts(token, BIOS_RED);
            putchar('\n', BIOS_RED);
            return;
        }
        
        uint8_t* dir_req_walker = (uint8_t*)&dir_entries;
        struct EXT2DirectoryEntry* entry;
        
        uint8_t to_find = '.';
        bool found_current = false;
        
        while (dir_req_walker < (uint8_t*)&dir_entries + sizeof(dir_entries)) {
            entry = (struct EXT2DirectoryEntry*)dir_req_walker;
            
            if(entry->inode == 0 || entry->rec_len == 0) break;
            
            if(entry->name_len == 1 && memcmp(entry->name, &to_find, 1) == 0){
                current_parent_inode = entry->inode;
                found_current = true;
                break;
            }
            
            dir_req_walker += entry->rec_len;
        }
        
        if(!found_current) {
            puts("mkdir: error getting inode for directory ", BIOS_RED);
            puts(token, BIOS_RED);
            putchar('\n', BIOS_RED);
            return;
        }
        
        *next_slash = saved_char;
        
        if(saved_char == '/') {
            token = next_slash + 1;
        } else {
            break;
        }
    }
}

void mv(char* arg1, char* arg2, uint32_t curr_dir_inode) {
    struct BlockBuffer dir_entries[MAX_BB_SIZE];
    memset(&dir_entries, 0x0, sizeof(dir_entries));
    char dot = '.';
    struct EXT2DriverRequest list_req = {
        .buf = &dir_entries,
        .buffer_size = sizeof(dir_entries),
        .is_directory = true,
        .name = &dot,
        .name_len = 1,
        .parent_inode = curr_dir_inode
    };
    int8_t list_ret;
    syscall_user(READ_DIRECTORY, (uint32_t)&list_req, (uint32_t)&list_ret, 0);

    uint32_t arg1_inode = 0;
    uint8_t arg1_type = 0;
    uint8_t* walker = (uint8_t*)&dir_entries;
    while (walker < (uint8_t*)&dir_entries + sizeof(dir_entries)) {
        struct EXT2DirectoryEntry* entry = (struct EXT2DirectoryEntry*)walker;
        if (entry->inode == 0 || entry->rec_len == 0) break;
        if (entry->name_len == strlen(arg1) && memcmp(entry->name, arg1, entry->name_len) == 0) {
            arg1_inode = entry->inode;
            arg1_type = entry->file_type;
            break;
        }
        walker += entry->rec_len;
    }
    if (arg1_inode == 0) {
        puts("mv: arg1 not found\n", BIOS_RED);
        return;
    }

    bool is_dir = (arg1_type == EXT2_FT_DIR);

    // baca arg1 param
    struct BlockBuffer data[MAX_BB_SIZE];
    memset(&data, 0x0, sizeof(data));
    struct EXT2DriverRequest data_req = {
        .buf = &data,
        .buffer_size = sizeof(data),
        .is_directory = is_dir,
        .parent_inode = arg1_inode,
        .name = &dot,
        .name_len = 1
    };
    int8_t retcode1;
    if (is_dir) {
        syscall_user(READ_DIRECTORY, (uint32_t)&data_req, (uint32_t)&retcode1, 0);
    } else {
        data_req.parent_inode = curr_dir_inode;
        data_req.name = arg1;
        data_req.name_len = strlen(arg1);
        syscall_user(READ, (uint32_t)&data_req, (uint32_t)&retcode1, 0);
    }
    if (retcode1 == 1) {
        puts("mv: arg1 is not a file \n", BIOS_RED);
        return;
    } else if (retcode1 == 2) {
        puts("mv: arg1 is too large to be copied \n", BIOS_RED);
        return;
    } else if (retcode1 == 3) {
        puts("mv: arg1 is not found \n", BIOS_RED);
        return;
    } else if (retcode1 == 4) {
        puts("mv: are you even in a parent folder\n", BIOS_RED);
        return;
    }

    //dir tujuan?
    struct BlockBuffer dest_entries[MAX_BB_SIZE];
    memset(&dest_entries, 0x0, sizeof(dest_entries));
    struct EXT2DriverRequest dest_req = {
        .buf = &dest_entries,
        .buffer_size = sizeof(dest_entries),
        .is_directory = true,
        .name = arg2,
        .name_len = strlen(arg2),
        .parent_inode = curr_dir_inode
    };
    int8_t retcode2;
    syscall_user(READ_DIRECTORY, (uint32_t)&dest_req, (uint32_t)&retcode2, 0x0);

    // req write
    if (retcode2 == 1 || retcode2 == 2) {
        puts("mv: arg2 is not a directory... renaming file to arg2\n", BIOS_YELLOW);
        data_req.name = arg2;
        data_req.name_len = strlen(arg2);
        data_req.parent_inode = curr_dir_inode;
    } else if (retcode2 == 3 || retcode2 == 4) {
        puts("mv: arg2 parent folder invalid \n", BIOS_RED);
        return;
    } else if (retcode2 == -1) {
        puts("mv: arg2 directory table may be too large, use <insert alternative> instead\n", BIOS_RED);
        return;
    } else if (retcode2 == 0) {
        // arg2 adalah direktori, cari inode-nya
        uint8_t* dest_walker = (uint8_t*)&dest_entries;
        struct EXT2DirectoryEntry* entry = (struct EXT2DirectoryEntry*)dest_walker;
        uint8_t to_find = '.';
        uint32_t dest_inode = 0;
        while (entry->inode != 0) {
            entry = (struct EXT2DirectoryEntry*)dest_walker;
            if (entry->name_len == 1 && memcmp(entry->name, &to_find, 1) == 0) {
                dest_inode = entry->inode;
                break;
            }
            dest_walker += entry->rec_len;
        }
        if (dest_inode == 0) {
            puts("mv: failed to find destination directory inode\n", BIOS_RED);
            return;
        }
        data_req.parent_inode = dest_inode;
        data_req.name = arg1;
        data_req.name_len = strlen(arg1);
    }

    //write ke tujuan
    int8_t retcode3;
    syscall_user(WRITE, (uint32_t)&data_req, (uint32_t)&retcode3, 0x0);
    if (retcode3 == 1) {
        puts("mv: file already exists \n", BIOS_RED);
        return;
    } else if (retcode3 == 2) {
        puts("mv: invalid parent directory (?) \n", BIOS_RED);
        return;
    } else if (retcode3 == 0) {
        puts("mv: success\n", BIOS_LIGHT_MAGENTA);
    } else {
        puts("mv: unknown error\n", BIOS_RED);
        return;
    }

    // hapus sumber
    struct EXT2DriverRequest del_req = {
        .buf = &data,
        .buffer_size = sizeof(data),
        .is_directory = is_dir,
        .name = arg1,
        .name_len = strlen(arg1),
        .parent_inode = curr_dir_inode
    };
    int8_t retcode_del;
    syscall_user(DELETE, (uint32_t)&del_req, (uint32_t)&retcode_del, 0x0);
    if (retcode_del == 1) {
        puts("mv: arg1 is not found... somehow... \n", BIOS_RED);
        return;
    } else if (retcode_del == 2) {
        puts("mv: arg1 is not empty... somehow... \n", BIOS_RED);
        return;
    } else if (retcode_del == 3) {
        puts("mv: arg1 parent folder invalid \n", BIOS_RED);
        return;
    } else if (retcode_del == -1) {
        puts("mv: what's happening here... ?\n", BIOS_RED);
        return;
    }
}

void rm(char* arg, uint32_t curr_dir_inode){
    if(arg == NULL) {
        puts("rm: usage: rm <filename>\n", BIOS_RED);
        return;
    }

    struct BlockBuffer dir_entries[MAX_BB_SIZE];
    memset(&dir_entries, 0x0, sizeof(dir_entries));

    char dot = '.';
    struct EXT2DriverRequest list_req = {
        .buf = &dir_entries,
        .buffer_size = sizeof(dir_entries),
        .is_directory = true,
        .name = &dot,
        .name_len = 1,
        .parent_inode = curr_dir_inode
    };

    int8_t list_result;
    syscall_user(READ_DIRECTORY, (uint32_t)&list_req, (uint32_t)&list_result, 0x0);
    
    if (list_result != 0) {
        puts("rm: failed to read current directory\n", BIOS_RED);
        return;
    }

    uint8_t* walker_ptr = (uint8_t*)&dir_entries;
    struct EXT2DirectoryEntry* entry;
    bool found = false;
    bool is_directory = false;
    uint32_t target_inode = 0;

    while (walker_ptr < (uint8_t*)&dir_entries + sizeof(dir_entries)) {
        entry = (struct EXT2DirectoryEntry*)walker_ptr;
        
        if (entry->inode == 0 || entry->rec_len == 0) break;

        // Check if this entry matches our target
        if (entry->name_len == strlen(arg) && 
            memcmp(entry->name, arg, entry->name_len) == 0) {
            
            found = true;
            is_directory = (entry->file_type == EXT2_FT_DIR);
            target_inode = entry->inode;
            break;
        }
        
        walker_ptr += entry->rec_len;
    }

    if (!found) {
        puts("rm: ", BIOS_RED);
        puts(arg, BIOS_RED);
        puts(": not found\n", BIOS_RED);
        return;
    }

    if (is_directory) {
        puts("rm: ", BIOS_YELLOW);
        puts(arg, BIOS_YELLOW);
        puts(": removing directory recursively\n", BIOS_YELLOW);
        
        rm_recursive(target_inode, arg, curr_dir_inode);
    } else {
        struct EXT2DriverRequest delete_req = {
            .buf = (uint8_t*)0x0,
            .buffer_size = 0x0,
            .is_directory = false,
            .name = arg,
            .name_len = strlen(arg),
            .parent_inode = curr_dir_inode
        };

        int8_t retcode;
        syscall_user(DELETE, (uint32_t)&delete_req, (uint32_t)&retcode, 0x0);

        puts("rm: ", BIOS_YELLOW);
        puts(arg, BIOS_YELLOW);

        if(retcode == 0){
            puts(": file successfully deleted", BIOS_YELLOW);
        }
        else if(retcode == 1){
            puts(": not found", BIOS_YELLOW);
        }
        else if(retcode == 3){
            puts(": parent folder invalid", BIOS_YELLOW);
        }
        else{
            puts(": error unknown", BIOS_YELLOW);
        }
        putchar('\n', BIOS_YELLOW);
    }
}

void rm_recursive(uint32_t target_inode, char* target_name, uint32_t parent_inode) {
    struct BlockBuffer dir_contents[MAX_BB_SIZE];
    memset(&dir_contents, 0x0, sizeof(dir_contents));

    char dot = '.';
    struct EXT2DriverRequest content_req = {
        .buf = &dir_contents,
        .buffer_size = sizeof(dir_contents),
        .is_directory = true,
        .name = &dot,
        .name_len = 1,
        .parent_inode = target_inode
    };

    int8_t content_result;
    syscall_user(READ_DIRECTORY, (uint32_t)&content_req, (uint32_t)&content_result, 0x0);
    
    if (content_result == 0) {
        uint8_t* walker_ptr = (uint8_t*)&dir_contents;

        while (walker_ptr < (uint8_t*)&dir_contents + sizeof(dir_contents)) {
            struct EXT2DirectoryEntry* entry_ptr = (struct EXT2DirectoryEntry*)walker_ptr;
            
            if (entry_ptr->inode == 0 || entry_ptr->rec_len == 0) break;
            
            if ((entry_ptr->name_len == 1 && entry_ptr->name[0] == '.') ||
               (entry_ptr->name_len == 2 && entry_ptr->name[0] == '.' && entry_ptr->name[1] == '.')) {
                walker_ptr += entry_ptr->rec_len;
                continue;
            }

            char entry_name[256];
            memset(entry_name, 0, sizeof(entry_name));
            memcpy(entry_name, entry_ptr->name, entry_ptr->name_len);

            puts("rm: removing ", BIOS_CYAN);
            puts(entry_name, BIOS_CYAN);

            if (entry_ptr->file_type == EXT2_FT_DIR) {
                puts(" (directory)", BIOS_CYAN);
                putchar('\n', BIOS_WHITE);
                rm_recursive(entry_ptr->inode, entry_name, target_inode);
            } else {
                puts(" (file)", BIOS_CYAN);
                putchar('\n', BIOS_WHITE);
                struct EXT2DriverRequest delete_file_req = {
                    .buf = (uint8_t*)0x0,
                    .buffer_size = 0x0,
                    .is_directory = false,
                    .name = entry_name,
                    .name_len = strlen(entry_name),
                    .parent_inode = target_inode
                };

                int8_t file_retcode;
                syscall_user(DELETE, (uint32_t)&delete_file_req, (uint32_t)&file_retcode, 0x0);
                
                if (file_retcode != 0) {
                    puts("rm: warning: failed to delete file ", BIOS_RED);
                    puts(entry_name, BIOS_RED);
                    putchar('\n', BIOS_WHITE);
                }
            }

            walker_ptr += entry_ptr->rec_len;
        }
    }

    struct EXT2DriverRequest delete_dir_req = {
        .buf = (uint8_t*)0x0,
        .buffer_size = 0x0,
        .is_directory = true,
        .name = target_name,
        .name_len = strlen(target_name),
        .parent_inode = parent_inode
    };

    int8_t dir_retcode;
    syscall_user(DELETE, (uint32_t)&delete_dir_req, (uint32_t)&dir_retcode, 0x0);

    puts("rm: ", BIOS_YELLOW);
    puts(target_name, BIOS_YELLOW);

    if(dir_retcode == 0){
        puts(": directory successfully deleted", BIOS_YELLOW);
    }
    else if(dir_retcode == 1){
        puts(": directory not found", BIOS_YELLOW);
    }
    else if(dir_retcode == 2){
        puts(": directory still not empty", BIOS_YELLOW);
    }
    else if(dir_retcode == 3){
        puts(": parent folder invalid", BIOS_YELLOW);
    }
    else{
        puts(": error deleting directory", BIOS_YELLOW);
    }
    putchar('\n', BIOS_YELLOW);
}

void find_recursive(uint32_t curr_inode, char* search_name, char* path, int* found) {
    if (*found) return; // Sudah ketemu, langsung keluar

    struct BlockBuffer dir_table[MAX_BB_SIZE];
    char dot = '.';
    struct EXT2DriverRequest req = {
        .buf = dir_table,
        .buffer_size = sizeof(dir_table),
        .is_directory = true,
        .name = &dot,
        .name_len = 1,
        .parent_inode = curr_inode
    };
    int8_t retcode;
    syscall_user(READ_DIRECTORY, (uint32_t)&req, (uint32_t)&retcode, 0);

    uint32_t entry_byte = 0;
    uint8_t* walker_ptr = (uint8_t*)dir_table;
    struct EXT2DirectoryEntry* entry_ptr;

    while (entry_byte < BLOCK_SIZE*MAX_BB_SIZE && !(*found)) {
        entry_ptr = (struct EXT2DirectoryEntry*)walker_ptr;

        if (entry_ptr->inode != 0 && entry_ptr->name_len > 0) {
            if (!(entry_ptr->name_len == 1 && entry_ptr->name[0] == '.') &&
                !(entry_ptr->name_len == 2 && entry_ptr->name[0] == '.' && entry_ptr->name[1] == '.')) {

                char entry_name[256] = {0};
                for (int i = 0; i < entry_ptr->name_len; i++)
                    entry_name[i] = entry_ptr->name[i];
                entry_name[entry_ptr->name_len] = '\0';

                char new_path[512];
                int path_len = 0;
                while (path[path_len] != '\0') {
                    new_path[path_len] = path[path_len];
                    path_len++;
                }
                if (!(path_len == 1 && path[0] == '/')) {
                    new_path[path_len++] = '/';
                }
                int en_len = 0;
                while (entry_name[en_len] != '\0') {
                    new_path[path_len++] = entry_name[en_len++];
                }
                new_path[path_len] = '\0';

                int match = 1;
                int i = 0;
                while (search_name[i] != '\0' && entry_name[i] != '\0') {
                    if (search_name[i] != entry_name[i]) {
                        match = 0;
                        break;
                    }
                    i++;
                }
                if (!(search_name[i] == '\0' && entry_name[i] == '\0')) match = 0;

                if (match) {
                    puts(new_path, BIOS_LIGHT_GREEN);
                    putchar('\n', BIOS_WHITE);
                    *found = 1;
                    return; // Langsung keluar
                }

                if (entry_ptr->file_type == EXT2_FT_DIR) {
                    find_recursive(entry_ptr->inode, search_name, new_path, found);
                }
            }
        }
        if (entry_ptr->rec_len == 0) break;
        entry_byte += entry_ptr->rec_len;
        walker_ptr += entry_ptr->rec_len;
    }
}

void find(char* filename, uint32_t start_inode) {
    if (filename == NULL || filename[0] == '\0') {
        puts("find: usage: find <filename>\n", BIOS_RED);
        return;
    }
    puts("Searching for '", BIOS_YELLOW);
    puts(filename, BIOS_YELLOW);
    puts("':\n", BIOS_YELLOW);

    // Pastikan null-terminated!
    char root_path[2] = {'/', '\0'};
    int found = 0;
    find_recursive(start_inode, filename, root_path, &found);

    if (!found) {
        puts("Not found\n", BIOS_RED);
    }
    puts("Search complete\n", BIOS_YELLOW);
}