#include "header/driver/keyboard.h"
#include "header/cpu/interrupt.h"
#include "header/cpu/portio.h"
#include "header/text/framebuffer.h"
#include "header/stdlib/string.h"

const char keyboard_scancode_1_to_ascii_map[256] = {
      0, 0x1B, '1', '2', '3', '4', '5', '6',  '7', '8', '9',  '0',  '-', '=', '\b', '\t',
    'q',  'w', 'e', 'r', 't', 'y', 'u', 'i',  'o', 'p', '[',  ']', '\n',   0,  'a',  's',
    'd',  'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`',   0, '\\',  'z', 'x',  'c',  'v',
    'b',  'n', 'm', ',', '.', '/',   0, '*',    0, ' ',   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0, '7', EXT_SCANCODE_UP, '9', '-', EXT_SCANCODE_LEFT,  '5', EXT_SCANCODE_RIGHT,  '+',  '1',
    EXT_SCANCODE_DOWN,  '3', '0', '.',   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,

      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
};


const char keyboard_scancode_1_to_ascii_map_shift[256] = {
      0, 0x1B, '!', '@', '#', '$', '%', '^',  '&', '*', '(',  ')',  '_', '+', '\b', '\t',
    'Q',  'W', 'E', 'R', 'T', 'Y', 'U', 'I',  'O', 'P', '{',  '}', '\n',   0,  'A',  'S',
    'D',  'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~',   0, '|',  'Z', 'X',  'C',  'V',
    'B',  'N', 'M', '<', '>', '?',   0, '*',    0, ' ',   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0, '7', EXT_SCANCODE_UP, '9', '-', EXT_SCANCODE_LEFT,  '5', EXT_SCANCODE_RIGHT,  '+',  '1',
    EXT_SCANCODE_DOWN,  '3', '0', '.',   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,

      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
};

static struct KeyboardDriverState keyboard_state;

/* ===================== Driver Interfaces ======================= */

void get_keyboard_buffer(char *buf){
    *buf = keyboard_state.keyboard_buffer;
    keyboard_state.keyboard_buffer = 0;
}

void keyboard_state_activate(void){
    keyboard_state.keyboard_input_on = true;
}

void keyboard_state_deactivate(void){
    keyboard_state.keyboard_input_on = false;
}

/* ========== Keyboard Interrupt Service Routine (ISR) ========== */

bool is_shift_pressed(void){
    return keyboard_state.shift_pressed;
}

// void is_shift_off(void){
//     keyboard_state.shift_pressed = false;
// }

void keyboard_isr(void) {
    uint8_t scancode = in(KEYBOARD_DATA_PORT);

    // deteksi extended scancode prefix (0xE0)
    if (scancode == EXTENDED_SCANCODE_BYTE) {
        keyboard_state.read_extended_mode = true;
        return;  
    }

    // jika extended mode, proses tombol lanjutan
    if (keyboard_state.read_extended_mode) {
        keyboard_state.read_extended_mode = false; 

        switch (scancode) {
            case EXT_SCANCODE_UP:
            case EXT_SCANCODE_DOWN:
            case EXT_SCANCODE_LEFT:
            case EXT_SCANCODE_RIGHT:
                if (keyboard_state.keyboard_input_on)
                    keyboard_state.keyboard_buffer = scancode;
                break;

            case KEY_RCTRL:
                keyboard_state.ctrl_pressed = true;
                break;
            case KEY_RCTRL_RELEASED:
                keyboard_state.ctrl_pressed = false;
                break;

            case KEY_RALT:
                keyboard_state.alt_pressed = true;
                break;
            case KEY_RALT_RELEASE:
                keyboard_state.alt_pressed = false;
                break;

            default:
                break;
        }

        return;  
    }

    // tangani tombol biasa/non-extended
    switch (scancode) {
        // untuk shift
        case KEY_LSHIFT:
        case KEY_RSHIFT:
            keyboard_state.shift_pressed = true;
            break; 
        case KEY_LSHIFT_RELEASE:
        case KEY_RSHIFT_RELEASE:
            keyboard_state.shift_pressed = false;
            break;

        // untuk Ctrl
        case KEY_LCTRL:
            keyboard_state.ctrl_pressed = true;
            break;
        case KEY_LCTRL_RELEASED:
            keyboard_state.ctrl_pressed = false;
            break;

        // untuk Alt 
        case KEY_LALT:
            keyboard_state.alt_pressed = true;
            break;
        case KEY_LALT_RELEASE:
            keyboard_state.alt_pressed = false;
            break;
        case KEY_CAPSLOCK:
                    keyboard_state.caps_lock_pressed = !keyboard_state.caps_lock_pressed;
                    break;

        default:
            if (scancode & 0x80) {
                    break; 
                }
            if (keyboard_state.keyboard_input_on) {
                char ascii_char = 0;
                if (keyboard_state.shift_pressed)
                    ascii_char = keyboard_scancode_1_to_ascii_map_shift[scancode];
                else{
                    ascii_char = keyboard_scancode_1_to_ascii_map[scancode];
                    if (keyboard_state.caps_lock_pressed && ascii_char >= 'a' && ascii_char <= 'z') {
                        ascii_char -= 32; 
                    }
                }
                if (ascii_char != 0) {
                    keyboard_state.keyboard_buffer = ascii_char;
                }
            }
            break;
    }

}