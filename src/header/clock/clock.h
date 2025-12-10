// src/header/clock/clock.h
#ifndef _CLOCK_H
#define _CLOCK_H

#include <stdint.h>
#include <stdbool.h>

// PIT timer frequency (must match interrupt.h)
#define PIT_TIMER_FREQUENCY 1000  // 1000 Hz = 1ms per tick

/**
 * Clock state structure
 */
struct ClockState {
    uint8_t hours;
    uint8_t minutes;
    uint8_t seconds;
    uint32_t ticks;
    bool initialized;
};

/**
 * Initialize the system clock from CMOS
 */
void clock_init(void);

/**
 * Called by timer interrupt to update clock
 * Should be called PIT_TIMER_FREQUENCY times per second
 */
void clock_tick(void);

/**
 * Get current time
 * 
 * @param hours   Pointer to store hours (0-23)
 * @param minutes Pointer to store minutes (0-59)
 * @param seconds Pointer to store seconds (0-59)
 */
void clock_get_time(uint8_t *hours, uint8_t *minutes, uint8_t *seconds);

/**
 * Set system time
 * 
 * @param hours   Hours (0-23)
 * @param minutes Minutes (0-59)
 * @param seconds Seconds (0-59)
 * @return true if successful, false if invalid values
 */
bool clock_set_time(uint8_t hours, uint8_t minutes, uint8_t seconds);

/**
 * Format current time as HH:MM:SS string
 * 
 * @param buffer Buffer to store formatted time (must be at least 9 bytes)
 */
void clock_format_time(char *buffer);

#endif