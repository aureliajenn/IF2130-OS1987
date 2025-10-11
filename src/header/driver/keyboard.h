#ifndef _KEYBOARD_H
#define _KEYBOARD_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
// #include "header/cpu/interrupt.h", ini nanti di uncomment klo interrupt udah jadi

#define EXT_SCANCODE_UP        0x48
#define EXT_SCANCODE_DOWN      0x50
#define EXT_SCANCODE_LEFT      0x4B
#define EXT_SCANCODE_RIGHT     0x4D

#define KEYBOARD_DATA_PORT     0x60
#define EXTENDED_SCANCODE_BYTE 0xE0

#define KEY_CAPSLOCK            0xF1
#define KEY_LSHIFT              0x2A
#define KEY_LCTRL               0xF3
#define KEY_LALT                0xF4
#define KEY_LWIN                0xF5
#define KEY_RSHIFT              0x36
#define KEY_RCTRL               0xF7
#define KEY_RALT                0xF8
#define KEY_RWIN                0xF9
#define KEY_ALEFT               0xFA
#define KEY_ARIGHT              0xFB
#define KEY_AUP                 0xFC
#define KEY_ADOWN               0xFD
#define KEY_LSHIFT_RELEASE      0xAA
#define KEY_RSHIFT_RELEASE      0xB6

/**
 * convert scancode values that correspond to ASCII printables
 * ascii_char = k[scancode]
 * 
 * By default, QEMU using scancode set 1 (from empirical testing)
 */
extern const char keyboard_scancode_1_to_ascii_map[256];

/**
 * ASCII map for scancodes with shift key pressed
 */
extern const char keyboard_scancode_1_to_ascii_map_shift[256];

/**
 * KeyboardDriverState - Contain all driver states
 * 
 * @param read_extended_mode Used for signaling next read is extended scancode (ex. arrow keys)
 * @param keyboard_input_on  Indicate whether keyboard ISR is activated or not
 * @param keyboard_buffer    Store keyboard input values in ASCII
 */
struct KeyboardDriverState {
    bool read_extended_mode;
    bool keyboard_input_on;
    bool shift_pressed;
    char keyboard_buffer;
} __attribute((packed));


/* ========== Driver Interfaces ========== */

// Activate keyboard ISR / start listen keyboard & save it to buffer
void keyboard_state_activate(void);

// Deactivate keyboard ISR / stop listening keyboard interrupt
void keyboard_state_deactivate(void);

// Get keyboard buffer value and flush the buffer
void get_keyboard_buffer(char *buf);



/* ========== Keyboard Interrupt Service Routine (ISR) ========== */

/**
 * Handle keyboard interrupt & process scancodes into ASCII character.
 * Will start listen and process keyboard scancode if keyboard_input_on.
 */
void keyboard_isr(void);

bool is_shift_pressed(void);

void is_shift_off(void);

#endif