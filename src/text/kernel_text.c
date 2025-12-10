#include "header/text/framebuffer.h"
#include "header/text/kernel_text.h"
#include "header/stdlib/stdtype.h"

extern uint8_t cursor_row;
extern uint8_t cursor_col;

/**
 * Scroll the screen up by one line
 */
static void scroll_screen(void) {
    // Move all lines up by one
    for (uint8_t row = 0; row < SHELL_HEIGHT - 1; row++) {
        for (uint8_t col = 0; col < FRAMEBUFFER_WIDTH; col++) {
            uint16_t src_offset = ((row + 1) * FRAMEBUFFER_WIDTH + col) * 2;
            uint16_t dst_offset = (row * FRAMEBUFFER_WIDTH + col) * 2;
            
            // Copy character and attribute
            FRAMEBUFFER_MEMORY_OFFSET[dst_offset] = FRAMEBUFFER_MEMORY_OFFSET[src_offset];
            FRAMEBUFFER_MEMORY_OFFSET[dst_offset + 1] = FRAMEBUFFER_MEMORY_OFFSET[src_offset + 1];
        }
    }
    
    // Clear the last line
    for (uint8_t col = 0; col < FRAMEBUFFER_WIDTH; col++) {
        framebuffer_write(SHELL_HEIGHT - 1, col, ' ', 0x07, 0x00);
    }
    
    // Move cursor to start of last line
    cursor_row = SHELL_HEIGHT - 1;
    cursor_col = 0;
}

/**
 * Handle newline - move to next line
 */
static void handle_newline(void) {
    cursor_col = 0;
    cursor_row++;
    
    if (cursor_row >= SHELL_HEIGHT) {
        cursor_row = SHELL_HEIGHT-1;
        scroll_screen();
    }
}

/**
 * Handle backspace - move cursor back and clear character
 */
static void handle_backspace(void) {
    if (cursor_col > 0) {
        cursor_col--;
        framebuffer_write(cursor_row, cursor_col, ' ', 0x07, 0x00);
    } else if (cursor_row > 0) {
        // Move to end of previous line
        cursor_row--;
        cursor_col = FRAMEBUFFER_WIDTH - 1;
    }
}

/**
 * Handle tab - move cursor to next tab stop (every 4 spaces)
 */
static void handle_tab(void) {
    uint8_t spaces = 4 - (cursor_col % 4);
    for (uint8_t i = 0; i < spaces; i++) {
        putchar(' ', 0x07);
    }
}

/**
 * Write a single character to the screen at current cursor position
 * 
 * @param c Character to write
 * @param color Color attribute (lower 4 bits: foreground, upper 4 bits: background)
 */
void putchar(char c, uint8_t color) {
    // Extract foreground and background colors
    uint8_t fg = color & 0x0F;
    uint8_t bg = (color >> 4) & 0x0F;
    
    // Handle special characters
    switch (c) {
        case '\n':
            handle_newline();
            break;
            
        case '\r':
            cursor_col = 0;
            break;
            
        case '\b':
            handle_backspace();
            break;
            
        case '\t':
            handle_tab();
            break;
            
        default:
            // Only print printable characters (ASCII 32-126)
            if (c >= 32 && c <= 126) {
                framebuffer_write(cursor_row, cursor_col, c, fg, bg);
                cursor_col++;
                
                // Move to next line if we reach end of line
                if (cursor_col >= FRAMEBUFFER_WIDTH) {
                    cursor_col = 0;
                    cursor_row++;
                    
                    if (cursor_row >= SHELL_HEIGHT) {
                        cursor_row = SHELL_HEIGHT - 1;
                        scroll_screen();
                    }
                }
            }
            break;
    }
    
    // Update hardware cursor position
    framebuffer_set_cursor(cursor_row, cursor_col);
}

/**
 * Write a string to the screen at current cursor position
 * 
 * @param str Pointer to string to write
 * @param len Length of string
 * @param color Color attribute (lower 4 bits: foreground, upper 4 bits: background)
 */
void puts(char *str, uint32_t len, uint8_t color) {
    for (uint32_t i = 0; i < len; i++) {
        putchar(str[i], color);
    }
}

/**
 * Set cursor position manually
 * 
 * @param row Row position (0-24)
 * @param col Column position (0-79)
 */
void set_cursor_position(uint8_t row, uint8_t col) {
    if (row < FRAMEBUFFER_HEIGHT && col < FRAMEBUFFER_WIDTH) {
        cursor_row = row;
        cursor_col = col;
        framebuffer_set_cursor(cursor_row, cursor_col);
    }
}

/**
 * Get current cursor position
 * 
 * @param row Pointer to store row position
 * @param col Pointer to store column position
 */
void get_cursor_position(uint8_t *row, uint8_t *col) {
    extern uint8_t cursor_row;
    extern uint8_t cursor_col;
    *row = cursor_row;
    *col = cursor_col;
}