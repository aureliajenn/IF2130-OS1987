#ifndef _CLOCK_H
#define _CLOCK_H

#include <stdint.h>
#include <stdbool.h>

/**
 * Clock state structure
 * Maintains the current time in hours, minutes, and seconds
 */
struct ClockState {
    uint8_t hours;      // 0-23
    uint8_t minutes;    // 0-59
    uint8_t seconds;    // 0-59
    uint32_t ticks;     // Internal tick counter for synchronization
    bool initialized;   // Whether clock has been initialized
};

/**
 * Initialize the clock system
 * Reads the initial time from CMOS RTC and sets up the clock state
 */
void clock_init(void);

/**
 * Update the clock on each timer tick
 * Should be called from the timer interrupt handler
 * Updates seconds, minutes, and hours based on PIT frequency
 */
void clock_tick(void);

/**
 * Get the current time
 * 
 * @param hours Pointer to store hours (0-23)
 * @param minutes Pointer to store minutes (0-59)
 * @param seconds Pointer to store seconds (0-59)
 */
void clock_get_time(uint8_t *hours, uint8_t *minutes, uint8_t *seconds);

/**
 * Set the current time manually
 * 
 * @param hours Hours to set (0-23)
 * @param minutes Minutes to set (0-59)
 * @param seconds Seconds to set (0-59)
 * @return true if time was set successfully, false if invalid values
 */
bool clock_set_time(uint8_t hours, uint8_t minutes, uint8_t seconds);

/**
 * Format time as HH:MM:SS string
 * 
 * @param buffer Buffer to store the formatted string (must be at least 9 bytes)
 */
void clock_format_time(char *buffer);

#endif