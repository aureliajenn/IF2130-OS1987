#include "header/driver/keyboard.h"
#include "header/cpu/interrupt.h"
#include "header/cpu/portio.h"
#include "header/text/framebuffer.h"
#include "header/stdlib/string.h"

// Define a keyboard_state
static struct KeyboardDriverState keyboard_state =
    {
        .read_extended_mode = false,
        .keyboard_input_on = false,
        .shift_pressed = false,
        .ctrl_pressed = false,
        .alt_pressed = false,
        .buffer_index = 0,
        .buffer_len = 0,
        .keyboard_buffer = {0},
};

const char keyboard_scancode_1_to_ascii_map[256] = {
    0,
    0x1B,
    '1',
    '2',
    '3',
    '4',
    '5',
    '6',
    '7',
    '8',
    '9',
    '0',
    '-',
    '=',
    '\b',
    '\t',
    'q',
    'w',
    'e',
    'r',
    't',
    'y',
    'u',
    'i',
    'o',
    'p',
    '[',
    ']',
    '\n',
    0,
    'a',
    's',
    'd',
    'f',
    'g',
    'h',
    'j',
    'k',
    'l',
    ';',
    '\'',
    '`',
    0,
    '\\',
    'z',
    'x',
    'c',
    'v',
    'b',
    'n',
    'm',
    ',',
    '.',
    '/',
    0,
    '*',
    0,
    ' ',
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    '7',
    EXT_SCANCODE_UP,
    '9',
    '-',
    EXT_SCANCODE_LEFT,
    '5',
    EXT_SCANCODE_RIGHT,
    '+',
    '1',
    EXT_SCANCODE_DOWN,
    '3',
    '0',
    '.',
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,

    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
};

const char keyboard_scancode_1_to_ascii_map_shift[256] = {
    0,
    0x1B,
    '!',
    '@',
    '#',
    '$',
    '%',
    '^',
    '&',
    '*',
    '(',
    ')',
    '_',
    '+',
    '\b',
    '\t',
    'Q',
    'W',
    'E',
    'R',
    'T',
    'Y',
    'U',
    'I',
    'O',
    'P',
    '{',
    '}',
    '\n',
    0,
    'A',
    'S',
    'D',
    'F',
    'G',
    'H',
    'J',
    'K',
    'L',
    ':',
    '"',
    '~',
    0,
    '|',
    'Z',
    'X',
    'C',
    'V',
    'B',
    'N',
    'M',
    '<',
    '>',
    '?',
    0,
    '*',
    0,
    ' ',
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    '7',
    EXT_SCANCODE_UP,
    '9',
    '-',
    EXT_SCANCODE_LEFT,
    '5',
    EXT_SCANCODE_RIGHT,
    '+',
    '1',
    EXT_SCANCODE_DOWN,
    '3',
    '0',
    '.',
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,

    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
};

static struct KeyboardDriverState keyboard_state;

/* ===================== Driver Interfaces ======================= */

void get_keyboard_buffer(char *buf)
{
    // copy entire buffer
    memcpy(buf, keyboard_state.keyboard_buffer, keyboard_state.buffer_len);

    // ensure null-termination so user-space gets a safe C-string
    if (keyboard_state.buffer_len < KEYBOARD_BUFFER_SIZE)
    {
        buf[keyboard_state.buffer_len] = '\0';
    }
    else
    {
        buf[KEYBOARD_BUFFER_SIZE - 1] = '\0';
    }

    // clear buffer after copy
    clear_keyboard_buffer();
}

void keyboard_state_activate(void)
{
    keyboard_state.keyboard_input_on = true;
    clear_keyboard_buffer();
}

void keyboard_state_deactivate(void)
{
    keyboard_state.keyboard_input_on = false;
}

void clear_keyboard_buffer()
{
    memset(keyboard_state.keyboard_buffer, 0, KEYBOARD_BUFFER_SIZE);
    keyboard_state.buffer_index = 0;
    keyboard_state.buffer_len = 0;
}

uint32_t get_kb_buf_idx()
{
    return keyboard_state.buffer_index;
}

uint32_t get_kb_buf_len()
{
    return keyboard_state.buffer_len;
}

char get_end_of_buffer()
{
    if (keyboard_state.buffer_len == 0)
        return 0; // buffer kosong

    return keyboard_state.keyboard_buffer[keyboard_state.buffer_len - 1];
}

/* ========== Keyboard Interrupt Service Routine (ISR) ========== */

bool is_shift_pressed(void)
{
    return keyboard_state.shift_pressed;
}

void is_shift_off(void)
{
    keyboard_state.shift_pressed = false;
}

bool is_scancode_printable(uint8_t scancode)
{
	// for more information on scancode
	// visit: https://www.millisecond.com/support/docs/current/html/language/scancodes.htm
	return (
	    (scancode != EXT_SCANCODE_DOWN &&
	    scancode != EXT_SCANCODE_LEFT &&
	    scancode != EXT_SCANCODE_RIGHT &&
	    scancode != EXT_SCANCODE_UP &&
	    scancode != EXTENDED_SCANCODE_BYTE &&
	    keyboard_scancode_1_to_ascii_map[scancode] > 32 &&
	    keyboard_scancode_1_to_ascii_map[scancode] < 127) ||
		scancode == 0x39); // Handle spacebar here, surely nothing bad is going to happen!
}

void keyboard_isr(void)
{
    uint8_t scancode = in(KEYBOARD_DATA_PORT);

    // Handle Shift key releases BEFORE skipping break codes
    if (scancode == 0xAA || scancode == 0xB6)
    { // Shift break codes
        keyboard_state.shift_pressed = false;
        pic_ack(IRQ_KEYBOARD);
        return;
    }

    // Skip other break codes (key release)
    if (scancode & 0x80)
    {
        pic_ack(IRQ_KEYBOARD);
        return;
    }

    // Skip if keyboard input is off
    if (!keyboard_state.keyboard_input_on)
    {
        pic_ack(IRQ_KEYBOARD);
        return;
    }

    // Handle Shift Key Press (make codes only)
    if (scancode == 0x2A || scancode == 0x36)
    {
        keyboard_state.shift_pressed = true;
        pic_ack(IRQ_KEYBOARD);
        return;
    }

    // Skip arrow keys (they cause problems)
    if (scancode == 0xE0)
    {
        pic_ack(IRQ_KEYBOARD);
        return;
    }

    char mapped_char = keyboard_scancode_1_to_ascii_map[scancode];
    const char shift_special_map[10] = {')', '!', '@', '#', '$', '%', '^', '&', '*', '('};
    const char shift_symbol_map[128] = {
        ['-'] = '_',
        ['='] = '+',
        ['['] = '{',
        [']'] = '}',
        ['\\'] = '|',
        [';'] = ':',
        ['\''] = '"',
        [','] = '<',
        ['.'] = '>',
        ['/'] = '?',
    };

    // Handle printable characters
    if (is_scancode_printable(scancode) && keyboard_state.buffer_index < KEYBOARD_BUFFER_SIZE - 1)
    {
        // Apply shift first
        if (keyboard_state.shift_pressed)
        {
            if (mapped_char >= 'a' && mapped_char <= 'z')
            {
                mapped_char -= 0x20; // Convert to uppercase
            }
            else if (mapped_char >= '0' && mapped_char <= '9')
            {
                mapped_char = shift_special_map[mapped_char - '0'];
            }
            else if (shift_symbol_map[(int)mapped_char])
            {
                mapped_char = shift_symbol_map[(int)mapped_char];
            }
        }

        // Add to buffer and display
        keyboard_state.keyboard_buffer[keyboard_state.buffer_index] = mapped_char;
        keyboard_state.buffer_index++;
        keyboard_state.buffer_len++;

        // Display character using framebuffer_put
        framebuffer_put(mapped_char, 0xF);
    }

    // Handle backspace
    else if (scancode == 0x0E)
    {
        if (keyboard_state.buffer_len > 0)
        {
            keyboard_state.buffer_index--;
            keyboard_state.buffer_len--;
            keyboard_state.keyboard_buffer[keyboard_state.buffer_index] = 0;

            // Move cursor back and clear character
            uint16_t cursor = framebuffer_get_cursor();
            uint16_t row = cursor / FRAMEBUFFER_WIDTH;
            uint16_t col = cursor % FRAMEBUFFER_WIDTH;

            if (col == 0 && row > 0)
            {
                // Move to end of previous line
                row--;
                col = FRAMEBUFFER_WIDTH - 1;
                // Find last non-space character
                while (col > 0 && framebuffer_read(row, col) == ' ')
                {
                    col--;
                }
                if (framebuffer_read(row, col) != ' ')
                {
                    col++;
                }
            }
            else if (col > 0)
            {
                col--;
            }

            framebuffer_write(row, col, ' ', 0xF, 0);
            framebuffer_set_cursor(row, col);
        }
    }

    // Handle enter
    else if (scancode == 0x1C)
    {
        keyboard_state.keyboard_buffer[keyboard_state.buffer_index] = '\n';
        keyboard_state.buffer_index++;
        keyboard_state.buffer_len++;
        framebuffer_newline();
    }

    pic_ack(IRQ_KEYBOARD);
}