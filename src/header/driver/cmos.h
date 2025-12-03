    #ifndef _CMOS_H
    #define _CMOS_H

    #include "../stdlib/stdtype.h"
    #include <stdint.h>

    #define CMOS_ADDRESS_PORT 0x70
    #define CMOS_DATA_PORT 0x71

    #define CMOS_REG_SECOND 0x00
    #define CMOS_REG_MINUTE 0x02
    #define CMOS_REG_HOUR 0x04
    #define CMOS_REG_DAY 0x07
    #define CMOS_REG_MONTH 0x08
    #define CMOS_REG_YEAR 0x09
    #define CMOS_REG_STATUS_A 0x0A
    #define CMOS_REG_STATUS_B 0x0B

    #define CMOS_STATUS_B_24HOUR 0x02
    #define CMOS_STATUS_B_BINARY 0x04 

    uint8_t cmos_read(uint8_t reg);
    void cmos_get_time(uint8_t *hours, uint8_t *minutes, uint8_t *seconds);
    uint8_t bcd_to_binary(uint8_t bcd);

    #endif