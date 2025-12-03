#include "header/clock/clock.h"
#include "header/driver/cmos.h"
#include "header/cpu/interrupt.h"

// Global clock state
static struct ClockState _clock_state = {
    .hours = 0,
    .minutes = 0,
    .seconds = 0,
    .ticks = 0,
    .initialized = false
};

void clock_init(void) {
    // Read current time from CMOS
    cmos_get_time(&_clock_state.hours, &_clock_state.minutes, &_clock_state.seconds);
    _clock_state.ticks = 0;
    _clock_state.initialized = true;
}

void clock_tick(void) {
    if (!_clock_state.initialized) {
        return;
    }

    _clock_state.ticks++;
    
    if (_clock_state.ticks >= PIT_TIMER_FREQUENCY) {
        _clock_state.ticks = 0;
        
        _clock_state.seconds++;
        
        if (_clock_state.seconds >= 60) {
            _clock_state.seconds = 0;
            _clock_state.minutes++;
            
            if (_clock_state.minutes >= 60) {
                _clock_state.minutes = 0;
                _clock_state.hours++;
                
                if (_clock_state.hours >= 24) {
                    _clock_state.hours = 0;
                }
            }
        }
    }
}

void clock_get_time(uint8_t *hours, uint8_t *minutes, uint8_t *seconds) {
    if (!_clock_state.initialized) {
        clock_init();
    }
    
    if (hours) {
        *hours = _clock_state.hours;
    }
    if (minutes) {
        *minutes = _clock_state.minutes;
    }
    if (seconds) {
        *seconds = _clock_state.seconds;
    }
}

bool clock_set_time(uint8_t hours, uint8_t minutes, uint8_t seconds) {
    if (hours >= 24 || minutes >= 60 || seconds >= 60) {
        return false;
    }
    
    // Disable interrupts while updating time
    __asm__ volatile("cli");
    
    _clock_state.hours = hours;
    _clock_state.minutes = minutes;
    _clock_state.seconds = seconds;
    _clock_state.ticks = 0;
    _clock_state.initialized = true;
    
    // Re-enable interrupts
    __asm__ volatile("sti");
    
    return true;
}

void clock_format_time(char *buffer) {
    if (!buffer || !_clock_state.initialized) {
        return;
    }

    buffer[0] = '0' + (_clock_state.hours / 10);
    buffer[1] = '0' + (_clock_state.hours % 10);
    buffer[2] = ':';
    buffer[3] = '0' + (_clock_state.minutes / 10);
    buffer[4] = '0' + (_clock_state.minutes % 10);
    buffer[5] = ':';
    buffer[6] = '0' + (_clock_state.seconds / 10);
    buffer[7] = '0' + (_clock_state.seconds % 10);
    buffer[8] = '\0';
}