#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/text/framebuffer.h"
#include "header/stdlib/string.h"
#include "header/cpu/portio.h"

uint8_t cursor_row = 0;
uint8_t cursor_col = 0;

void framebuffer_write(uint8_t row, uint8_t col, char c, uint8_t fg, uint8_t bg) {
    uint16_t location = (FRAMEBUFFER_WIDTH * row + col) * 2;
    FRAMEBUFFER_MEMORY_OFFSET[location] = (uint8_t)c;
    FRAMEBUFFER_MEMORY_OFFSET[location+1] = (bg << 4) | (fg & 0b00001111);
}

void framebuffer_set_cursor(uint8_t r, uint8_t c) {
    cursor_row = r;
    cursor_col = c;

    uint16_t location = r * FRAMEBUFFER_WIDTH + c;

    out(CURSOR_PORT_CMD, 0x0E);
    out(CURSOR_PORT_DATA, (uint8_t)((location >> 8) & 0xFF));

    out(CURSOR_PORT_CMD, 0x0F);
    out(CURSOR_PORT_DATA, (uint8_t)(location & 0xFF));
}

void framebuffer_clear(void) {
    for (uint16_t i = 0; i < FRAMEBUFFER_HEIGHT; i++) {
        for (uint16_t j = 0; j < FRAMEBUFFER_WIDTH; j++) {
            framebuffer_write(i, j, ' ', 0x07, 0x00);
        }
    }
    cursor_row = 0;
    cursor_col = 0;
    framebuffer_set_cursor(0, 0); 
}