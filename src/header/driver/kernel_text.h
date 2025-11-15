#ifndef _KERNEL_TEXT_H
#define _KERNEL_TEXT_H

#include "header/text/framebuffer.h"

/**
 * Put character to framebuffer
 * @param c character
 * @param color character color
 */
void putchar(char c, uint8_t color);

/**
 * Put string to framebuffer, with length for safer user
 * @param str string
 * @param strlen string length
 * @param color character color
 */
void puts_len(char* str, uint8_t strlen, uint8_t color);

/**
 * Put string to framebuffer
 * @param str string
 * @param color character color
 */
void puts(char* str, uint8_t color);

#endif