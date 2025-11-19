#ifndef _KERNEL_TEXT_H
#define _KERNEL_TEXT_H

#include <stdint.h>

/**
 * Write a single character to the screen at current cursor position
 * Handles special characters: \n, \r, \b, \t
 * 
 * @param c Character to write
 * @param color Color attribute (format: 0xBF where B=background, F=foreground)
 *              Example: 0x0F = white text on black background
 *                       0x4E = yellow text on red background
 */
void putchar(char c, uint8_t color);

/**
 * Write a string to the screen at current cursor position
 * 
 * @param str Pointer to string to write
 * @param len Length of string (number of characters)
 * @param color Color attribute (same format as putchar)
 */
void puts(char *str, uint32_t len, uint8_t color);

/**
 * Set cursor position manually
 * 
 * @param row Row position (0-24)
 * @param col Column position (0-79)
 */
void set_cursor_position(uint8_t row, uint8_t col);

/**
 * Get current cursor position
 * 
 * @param row Pointer to store row position
 * @param col Pointer to store column position
 */
void get_cursor_position(uint8_t *row, uint8_t *col);

#endif