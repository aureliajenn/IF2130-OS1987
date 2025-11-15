#ifndef USER_SHELL_H
#define USER_SHELL_H

#include "header/filesystem/ext2.h"
#include "header/stdlib/string.h"
#include "header/shell/user-command.h"

#define BIOS_BLACK          0b0000
#define BIOS_BLUE           0b0001
#define BIOS_GREEN          0b0010
#define BIOS_CYAN           0b0011
#define BIOS_RED            0b0100
#define BIOS_MAGENTA        0b0101
#define BIOS_BROWN          0b0110
#define BIOS_GREY           0b0111   // Also called LIGHT GREY
#define BIOS_DARK_GREY      0b1000
#define BIOS_LIGHT_BLUE     0b1001
#define BIOS_LIGHT_GREEN    0b1010
#define BIOS_LIGHT_CYAN     0b1011
#define BIOS_LIGHT_RED      0b1100
#define BIOS_LIGHT_MAGENTA  0b1101
#define BIOS_YELLOW         0b1110
#define BIOS_WHITE          0b1111


#define READ 0 
#define READ_DIRECTORY 1 
#define WRITE 2 
#define DELETE 3
#define GET_KEYBOARD_BUFFER 4
#define PUT 5 
#define PUTS 6 
#define ACTIVATE_KEYBOARD 7 
#define DEACTIVATE_KEYBOARD 8
#define GET_PROMPT 9
#define CLEAR_FRAMEBUFFER 10

#define PROMPT_SIZE 1024 // Maximum length for a prompt
#define MAX_DIR_NAME 256 // Maximum length of directory name, including null terminator

#define MAX_BB_SIZE 4 // Blockbuffer bb[4] 

struct ShellState {
        char curr_dir_name[MAX_DIR_NAME];
        char path_to_curr_dir[MAX_DIR_NAME*4];
        uint32_t curr_dir_inode;
        uint32_t parent_inode;
        char prompt[PROMPT_SIZE];
        uint32_t prompt_len;
} __attribute__((packed));

extern struct ShellState shell_state;

void start_user_shell(void);

/**
 * @brief system call for shell
 */
void syscall_user(uint32_t eax, uint32_t ebx, uint32_t ecx, uint32_t edx);

/**
 * @brief initialize shell state
 */
void init_shell_state(void);

/**
 * @brief print current directory, manipulate ShellState
 */
void print_curr_dir(void);

/**
 * @brief syscall to framebuffer puts
 */
void puts(char* buffer, uint8_t color);

/**
 * @brief syscall to framebuffer putchar
 */
void putchar(char buffer,uint8_t color);

/**
 * @brief clears prompt in shell state
 */
void clear_prompt();

/**
 * @brief gets prompt from keyboard input
 */
void get_prompt();

#endif