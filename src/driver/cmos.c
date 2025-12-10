#include "header/driver/cmos.h"
#include "header/cpu/portio.h"
#include "header/cpu/interrupt.h"

/**
 * Read a value from a CMOS register
 * 
 * @param reg The register number to read from
 * @return The value read from the CMOS register
 */
uint8_t cmos_read(uint8_t reg) {
    out(CMOS_ADDRESS_PORT, 0x80 | reg);
    return in(CMOS_DATA_PORT);
}

/**
 * Convert BCD (Binary Coded Decimal) to binary
 * 
 * @param bcd The BCD value to convert
 * @return The binary representation of the BCD value
 */
uint8_t bcd_to_binary(uint8_t bcd) {
    return ((bcd & 0xF0) >> 4) * 10 + (bcd & 0x0F);
}

/**
 * Get the current time from CMOS RTC
 * 
 * @param hours Pointer to store hours (0-23)
 * @param minutes Pointer to store minutes (0-59)
 * @param seconds Pointer to store seconds (0-59)
 */
void cmos_get_time(uint8_t *hours, uint8_t *minutes, uint8_t *seconds) {
    uint8_t status_b;
    
    status_b = cmos_read(CMOS_REG_STATUS_B);
    
    *seconds = cmos_read(CMOS_REG_SECOND);
    *minutes = cmos_read(CMOS_REG_MINUTE);
    *hours = cmos_read(CMOS_REG_HOUR);
    
    if (!(status_b & CMOS_STATUS_B_BINARY)) {
        *seconds = bcd_to_binary(*seconds);
        *minutes = bcd_to_binary(*minutes);
        *hours = bcd_to_binary(*hours);
    }
    
    if (!(status_b & CMOS_STATUS_B_24HOUR) && (*hours & 0x80)) {
        *hours = ((*hours & 0x7F) + 12) % 24;
    }
    *hours = (*hours + 7)%24;
}