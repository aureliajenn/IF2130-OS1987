#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/text/framebuffer.h"
#include "header/stdlib/string.h"
#include "header/cpu/portio.h"

void framebuffer_write(uint8_t row, uint8_t col, char c, uint8_t fg, uint8_t bg)
{
    // TODO : Implement
    uint16_t location = (FRAMEBUFFER_WIDTH * row + col) * 2;
    FRAMEBUFFER_MEMORY_OFFSET[location] = (uint8_t)c;
    FRAMEBUFFER_MEMORY_OFFSET[location + 1] = (bg << 4) | (fg & 0b00001111);
}

uint8_t framebuffer_read(uint8_t row, uint8_t col)
{
        volatile uint16_t *where = (volatile uint16_t *)FRAMEBUFFER_MEMORY_OFFSET;
        where += (row * FRAMEBUFFER_WIDTH + col);
        return (uint8_t)(*where & 0xFF); //return char
}

void framebuffer_set_cursor(uint8_t r, uint8_t c)
{
    // TODO : Implement
    uint16_t location = r * FRAMEBUFFER_WIDTH + c;

    out(CURSOR_PORT_CMD, 0x0E);
    out(CURSOR_PORT_DATA, (uint8_t)((location >> 8) & 0xFF));

    out(CURSOR_PORT_CMD, 0x0F);
    out(CURSOR_PORT_DATA, (uint8_t)(location & 0xFF));
}

uint16_t framebuffer_get_cursor()
{
    uint16_t high_loc;
    uint8_t low_loc;
    uint16_t location;

    out(CURSOR_PORT_CMD, 0x0F);
    low_loc = in(CURSOR_PORT_DATA);
    out(CURSOR_PORT_CMD, 0x0E);
    high_loc = in(CURSOR_PORT_DATA);

    location = (high_loc << 8) | low_loc;
    return location;
}

void framebuffer_clear(void)
{
    // TODO : Implement
    // memset(FRAMEBUFFER_MEMORY_OFFSET, 0, sizeof(FRAMEBUFFER_MEMORY_OFFSET));
    for (uint16_t i = 0; i < FRAMEBUFFER_HEIGHT; i++)
    {
        for (uint16_t j = 0; j < FRAMEBUFFER_WIDTH; j++)
        {
            framebuffer_write(i, j, ' ', 0x07, 0x00);
        }
    }
}

void framebuffer_scrollup(void)
{
    memmove(FRAMEBUFFER_MEMORY_OFFSET,
            FRAMEBUFFER_MEMORY_OFFSET + FRAMEBUFFER_WIDTH * 2,
            sizeof(uint16_t) * FRAMEBUFFER_WIDTH * (FRAMEBUFFER_HEIGHT - 1));

    // clear last row
    for (uint8_t col = 0; col < FRAMEBUFFER_WIDTH; col++)
    {
        framebuffer_write(FRAMEBUFFER_HEIGHT - 1, col, ' ', 0x07, 0x00);
    }

    framebuffer_set_cursor(FRAMEBUFFER_HEIGHT - 1, 0);
}

void framebuffer_scrolldown(void)
{
    int row = 0;

    for (row = FRAMEBUFFER_HEIGHT - 2; row > 0; row--)
    {
        uint16_t *upper_row = (uint16_t *)(FRAMEBUFFER_MEMORY_OFFSET) + (row * FRAMEBUFFER_WIDTH);
        uint16_t *lower_row = (uint16_t *)(FRAMEBUFFER_MEMORY_OFFSET) + ((row + 1) * FRAMEBUFFER_WIDTH);

        memcpy(lower_row, upper_row, FRAMEBUFFER_WIDTH * sizeof(uint16_t));
    }

    uint16_t *first_row = (uint16_t *)(FRAMEBUFFER_MEMORY_OFFSET);
    memset(first_row, 0, FRAMEBUFFER_WIDTH * sizeof(uint16_t)); // clear first row
}

void framebuffer_newline(void)
{
    uint16_t cursor = framebuffer_get_cursor();
    uint16_t row = cursor / FRAMEBUFFER_WIDTH;

    // Pindah ke baris berikutnya
    row++;

    // Jika sudah di baris terakhir → scroll up
    if (row >= FRAMEBUFFER_HEIGHT)
    {
        framebuffer_scrollup();
        row = FRAMEBUFFER_HEIGHT - 1;
    }

    // Set cursor ke awal baris
    framebuffer_set_cursor(row, 0);
}

void framebuffer_put(char c, uint8_t fg_color)
{
    uint16_t cursor = framebuffer_get_cursor();
    uint16_t row = cursor / FRAMEBUFFER_WIDTH;
    uint16_t col = cursor % FRAMEBUFFER_WIDTH;

    // Handle newline
    if (c == '\n')
    {
        framebuffer_newline();
        return;
    }

    // Tulis karakter
    framebuffer_write(row, col, c, fg_color, 0x00); // background hitam

    // Geser cursor ke kanan
    col++;

    // Kalau melewati akhir line → newline
    if (col >= FRAMEBUFFER_WIDTH)
    {
        framebuffer_newline();
    }
    else
    {
        framebuffer_set_cursor(row, col);
    }
}
