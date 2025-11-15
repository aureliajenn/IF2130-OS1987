#include <stdint.h>
#include "header/shell/user-shell.h"
#include "header/shell/user-command.h"
#include "header/stdlib/string.h"

#define BLOCK_COUNT 16
#define FREQ 440

struct ShellState shell_state = {
    .curr_dir_name = ".",
    .path_to_curr_dir = "/",
    .prompt = "",
    .prompt_len = 0,
    .curr_dir_inode = 2,
    .parent_inode = 2,
};

extern int user_shell_main(void);

void start_user_shell(void) {
    asm volatile("sti");
    (void) user_shell_main();
    for (;;) asm volatile("hlt");
}

void syscall_user_user(uint32_t eax, uint32_t ebx, uint32_t ecx, uint32_t edx)
{
    __asm__ volatile("mov %0, %%ebx" : /* <Empty> */ : "r"(ebx));
    __asm__ volatile("mov %0, %%ecx" : /* <Empty> */ : "r"(ecx));
    __asm__ volatile("mov %0, %%edx" : /* <Empty> */ : "r"(edx));
    __asm__ volatile("mov %0, %%eax" : /* <Empty> */ : "r"(eax));
    // Note : gcc usually use %eax as intermediate register,
    //        so it need to be the last one to mov
    __asm__ volatile("int $0x30");
}

void init_shell_state(void)
{
    memset(&shell_state.curr_dir_name, 0x0, MAX_DIR_NAME);
    memset(&shell_state.path_to_curr_dir, 0x0, MAX_DIR_NAME * 4);
    shell_state.curr_dir_inode = 2;
    shell_state.curr_dir_name[0] = '.';
    shell_state.curr_dir_name[1] = '\0';
    shell_state.path_to_curr_dir[0] = '/';
    shell_state.path_to_curr_dir[1] = '\0';
    shell_state.parent_inode = 2;
    memset(&shell_state.prompt, 0x0, PROMPT_SIZE);
}

void print_curr_dir(void)
{
    struct BlockBuffer dir_table[MAX_BB_SIZE];
    struct EXT2DriverRequest request;
    int8_t retcode;
    uint32_t parent_inode = shell_state.parent_inode;
    uint32_t curr_inode = shell_state.curr_dir_inode;

    memset(shell_state.path_to_curr_dir, 0x0, MAX_DIR_NAME * 4);
    shell_state.path_to_curr_dir[0] = '/';

    memset(dir_table, 0x0, BLOCK_SIZE * MAX_BB_SIZE);

    request.buf = dir_table;
    request.buffer_size = sizeof(dir_table);
    request.name = "..\0";
    request.name_len = 2;
    request.parent_inode = shell_state.curr_dir_inode;
    request.is_directory = true;

    while (curr_inode != 2)
    {

        syscall_user(READ_DIRECTORY, (uint32_t)&request, (uint32_t)&retcode, 0);

        uint32_t entry_byte = 0;
        uint8_t *walker_ptr = (uint8_t *)dir_table;
        struct EXT2DirectoryEntry *entry_ptr = (struct EXT2DirectoryEntry *)dir_table;

        uint32_t temp_inode = 0;

        while (entry_byte < BLOCK_SIZE * MAX_BB_SIZE)
        {

            entry_ptr = (struct EXT2DirectoryEntry *)walker_ptr;

            if (!memcmp(entry_ptr->name, "..", 2))
            {
                temp_inode = parent_inode;
                parent_inode = entry_ptr->inode;
            }
            else if (entry_ptr->inode == curr_inode)
            {
                memmove(&shell_state.path_to_curr_dir[entry_ptr->name_len + 1], shell_state.path_to_curr_dir, strlen(shell_state.path_to_curr_dir));
                memcpy(&shell_state.path_to_curr_dir[1], entry_ptr->name, entry_ptr->name_len);
                shell_state.path_to_curr_dir[0] = '/';
                curr_inode = temp_inode;
                break;
            }
            entry_byte += entry_ptr->rec_len;
            walker_ptr += entry_ptr->rec_len;
        }

        request.parent_inode = curr_inode;
    }

    puts(shell_state.path_to_curr_dir, BIOS_CYAN);
}

void puts(char *buffer, uint8_t color)
{
    syscall_user(PUTS, (uint32_t)buffer, (uint32_t)strlen(buffer), (uint32_t)color);
}

void putchar(char buffer, uint8_t color)
{
    syscall_user(PUT, (uint32_t)buffer, (uint32_t)color, 0x0);
}

void clear_prompt()
{
    shell_state.prompt_len = 0;
    memset(shell_state.prompt, 0x0, PROMPT_SIZE);
};

int simple_atoi(const char *str)
{
    int res = 0;
    int i = 0;
    // Lewati spasi di awal jika ada
    while (str[i] == ' ')
    {
        i++;
    }
    // Proses digit
    while (str[i] >= '0' && str[i] <= '9')
    {
        res = res * 10 + (str[i] - '0');
        i++;
    }
    return res;
}

void run_prompt()
{
    char raw_input[PROMPT_SIZE];
    memcpy(raw_input, shell_state.prompt, PROMPT_SIZE);
    char *token = my_strtok(shell_state.prompt, ' ');
    if (memcmp(token, "ls", 2) == 0)
    {
        ls(shell_state.curr_dir_inode);
    }
    else if (memcmp(token, "mkdir", 5) == 0)
    {
        char *arg = my_strtok(NULL, '\0');
        mkdir(arg, shell_state.curr_dir_inode);
    }
    else if (memcmp(token, "cd", 2) == 0)
    {
        char *arg = my_strtok(NULL, '\0');
        uint32_t curr_inode = shell_state.curr_dir_inode;
        uint32_t parent_inode = shell_state.parent_inode;
        cd(arg, &curr_inode, &parent_inode);
        shell_state.parent_inode = parent_inode;
        shell_state.curr_dir_inode = curr_inode;
    }
    else if (memcmp(token, "rm", 2) == 0)
    {
        char *arg = my_strtok(NULL, '\0');
        rm(arg, shell_state.curr_dir_inode);
    }
    else if (memcmp(token, "cat", 3) == 0)
    {
        char *arg = my_strtok(NULL, '\0');
        cat(arg, shell_state.curr_dir_inode);
    }
    else if (memcmp(token, "cp", 2) == 0)
    {
        char *arg1 = my_strtok(NULL, ' ');
        char *arg2 = my_strtok(NULL, '\0');
        cp(arg1, arg2, shell_state.curr_dir_inode);
    }
    else if (memcmp(token, "mv", 2) == 0)
    {
        char *arg1 = my_strtok(NULL, ' ');
        char *arg2 = my_strtok(NULL, '\0');
        mv(arg1, arg2, shell_state.curr_dir_inode);
    }
    else if (memcmp(token, "grep", 4) == 0)
    {
        char *pattern = my_strtok(NULL, ' ');
        char *filename = my_strtok(NULL, '\0');
        grep(pattern, filename, shell_state.curr_dir_inode);
    }
    else if (memcmp(token, "find", 4) == 0)
    {
        char *arg = my_strtok(NULL, '\0'); // file/folder yang dicari
        find(arg, 2);                      // 2 = inode root
    }
    else if (memcmp(token, "clear", 5) == 0)
    {
        syscall_user(CLEAR_FRAMEBUFFER, 0, 0, 0);
    }
    else if (memcmp(token, "help", 4) == 0)
    {
        puts("List Of Available Commands:", BIOS_YELLOW);
        putchar('\n', BIOS_WHITE);
        puts("help ", BIOS_LIGHT_RED);
        puts("cat ", BIOS_LIGHT_RED);
        puts("ls ", BIOS_LIGHT_RED);
        puts("mv ", BIOS_LIGHT_RED);
        puts("cp ", BIOS_LIGHT_RED);
        puts("mkdir ", BIOS_LIGHT_RED);
        puts("cd ", BIOS_LIGHT_RED);
        puts("rm ", BIOS_LIGHT_RED);
        puts("find ", BIOS_LIGHT_RED);
        puts("clear ", BIOS_LIGHT_RED);
        putchar('\n', BIOS_WHITE);
    }
    else
    {
        puts(shell_state.prompt, BIOS_LIGHT_RED);
        puts(": Command Not Found", BIOS_LIGHT_RED);
        putchar('\n', BIOS_WHITE);
    }
}

void get_prompt()
{
    clear_prompt();

    char end_of_buffer = '\0';
    char buf[1024];

    while (1)
    {
        syscall_user(GET_PROMPT, (uint32_t)&end_of_buffer, (uint32_t)&shell_state.prompt_len, (uint32_t)buf);

        if (end_of_buffer == '\n')
        {
            shell_state.prompt_len -= 1;
            memcpy(shell_state.prompt, buf, shell_state.prompt_len);
            break;
        }
    }

    shell_state.prompt[shell_state.prompt_len] = '\0';
}

void grep(char *pattern, char *filename, uint32_t curr_dir_inode)
{
    if (pattern == NULL || filename == NULL)
    {
        puts("Usage: grep <pattern> <file>\n", BIOS_LIGHT_RED);
        return;
    }

    struct EXT2DriverRequest req;
    char filebuf[2048];
    int8_t retcode;

    // Prepare request
    memset(filebuf, 0, sizeof(filebuf));
    req.buf = filebuf;
    req.buffer_size = sizeof(filebuf);
    req.parent_inode = curr_dir_inode;
    req.name = filename;
    req.name_len = strlen(filename);
    req.is_directory = false;

    // Read file
    syscall_user(READ, (uint32_t)&req, (uint32_t)&retcode, 0);

    if (retcode != 0)
    {
        puts("grep: file not found\n", BIOS_LIGHT_RED);
        return;
    }

    // Scan line-by-line
    char linebuf[512];
    int li = 0;

    for (int i = 0; filebuf[i] != '\0'; i++)
    {
        if (filebuf[i] == '\n' || li >= 510)
        {
            linebuf[li] = '\0';

            // Matching
            if (strstr(linebuf, pattern) != NULL)
            {
                puts(linebuf, BIOS_WHITE);
                putchar('\n', BIOS_WHITE);
            }

            li = 0;
        }
        else
        {
            linebuf[li++] = filebuf[i];
        }
    }

    // Last pending line (if file doesn't end with newline)
    if (li > 0)
    {
        linebuf[li] = '\0';
        if (strstr(linebuf, pattern) != NULL)
        {
            puts(linebuf, BIOS_WHITE);
            putchar('\n', BIOS_WHITE);
        }
    }
}

int main(void)
{
    init_shell_state();
    syscall_user(ACTIVATE_KEYBOARD, 0, 0, 0);
    speaker_init();

    // Write initial files
    char hitchcock_buf[255] = "Sensei, jinsei soudan desu \n Kono saki dounara raku desu ka \n Sonna no dare mo wakari wa shinai yo nante iwaremasu ka \n Hora, kurushisa nante hoshii wake nai \n Nani mo shinaide ikite itai \n Aozora dake ga mitai no wa wagamama desu ka";

    struct EXT2DriverRequest hitchcock_verse = {
        .buf = hitchcock_buf,
        .buffer_size = 255,
        .is_directory = false,
        .name = "Weebs",
        .name_len = 5,
        .parent_inode = shell_state.curr_dir_inode
    };
    

    int8_t retcode_hitchcock;
    syscall_user(READ, (uint32_t)&hitchcock_verse, (uint32_t)&retcode_hitchcock, 0x0);

    while (true)
    {
        puts("OS1987@OS-IF2130", BIOS_LIGHT_GREEN);
        puts(":", BIOS_WHITE);
        print_curr_dir();
        puts("$ ", BIOS_WHITE);
        get_prompt();
        run_prompt();
    }

    return 0;
}