#ifndef _FRAMEBUFFER_H
#define _FRAMEBUFFER_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define FRAMEBUFFER_MEMORY_OFFSET ((uint8_t*) 0xC00B8000) // sebelumnya ini 0xB8000 
#define CURSOR_PORT_CMD    0x03D4
#define CURSOR_PORT_DATA   0x03D5
#define FRAMEBUFFER_HEIGHT 25
#define FRAMEBUFFER_WIDTH 80

/**
 * Terminal framebuffer
 * Resolution: 80x25
 * Starting at FRAMEBUFFER_MEMORY_OFFSET,
 * - Even number memory: Character, 8-bit
 * - Odd number memory:  Character color lower 4-bit, Background color upper 4-bit
*/

/**
 * Set framebuffer character and color with corresponding parameter values.
 * More details: https://en.wikipedia.org/wiki/BIOS_color_attributes
 *
 * @param row Vertical location (index start 0)
 * @param col Horizontal location (index start 0)
 * @param c   Character
 * @param fg  Foreground / Character color
 * @param bg  Background color
 */
void framebuffer_write(uint8_t row, uint8_t col, char c, uint8_t fg, uint8_t bg);

/**
 * Get framebuffer value at position (row, col)
*/
uint8_t framebuffer_read(uint8_t row, uint8_t col);

/**
 * Set cursor to specified location. Row and column starts from 0
 * 
 * @param r row
 * @param c column
*/
void framebuffer_set_cursor(uint8_t r, uint8_t c);

/**
 * Get current cursor location. Position is defined as r * width + c
*/
uint16_t framebuffer_get_cursor();

/**
 * Set all cell in framebuffer character to 0x00 (empty character)
 * and color to 0x07 (gray character & black background)
 * Extra note: It's allowed to use different color palette for this
 *
 */
void framebuffer_clear(void);

/**
 * Scroll framebuffer up by 1 row
 * The last row will be cleared
*/
void framebuffer_scrollup(void);

/**
 * Scroll framebuffer down by 1 row
 * The last row will be cleared
*/
void framebuffer_scrolldown(void);

/**
 * Adding a newline to the framebuffer
*/
void framebuffer_newline(void);

/**
 * Put a character to the framebuffer at the current cursor position 
 * get cursor position by: framebuffer state or get_cursor_position
 * move the cursor to the next position
 * If the cursor is at the end of the line, it will move to the next line
 * @param c character to be printed
 * @param fg_color foreground color
*/
void framebuffer_put(char c, uint8_t fg_color);

#endif