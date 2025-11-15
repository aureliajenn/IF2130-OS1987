#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "header/stdlib/string.h"

void* memset(void *s, int c, size_t n) {
    uint8_t *buf = (uint8_t*) s;
    for (size_t i = 0; i < n; i++)
        buf[i] = (uint8_t) c;
    return s;
}

void* memcpy(void* restrict dest, const void* restrict src, size_t n) {
    uint8_t *dstbuf       = (uint8_t*) dest;
    const uint8_t *srcbuf = (const uint8_t*) src;
    for (size_t i = 0; i < n; i++)
        dstbuf[i] = srcbuf[i];
    return dstbuf;
}

int memcmp(const void *s1, const void *s2, size_t n) {
    const uint8_t *buf1 = (const uint8_t*) s1;
    const uint8_t *buf2 = (const uint8_t*) s2;
    for (size_t i = 0; i < n; i++) {
        if (buf1[i] < buf2[i])
            return -1;
        else if (buf1[i] > buf2[i])
            return 1;
    }

    return 0;
}

void *memmove(void *dest, const void *src, size_t n) {
    uint8_t *dstbuf       = (uint8_t*) dest;
    const uint8_t *srcbuf = (const uint8_t*) src;
    if (dstbuf < srcbuf) {
        for (size_t i = 0; i < n; i++)
            dstbuf[i]   = srcbuf[i];
    } else {
        for (size_t i = n; i != 0; i--)
            dstbuf[i-1] = srcbuf[i-1];
    }

    return dest;
}

size_t strlen(const char *s) {
    const char *p = s;
    while (*p) {
        p++;
    }
    return p - s;
}

uint16_t countWords(char* str) {
    uint16_t count = 0;
    bool inWord = false;
    size_t len = strlen(str);
    
    for (size_t i = 0; i < len; i++) {
        if (str[i] != ' ' && str[i] != '\t' && str[i] != '\n') {
            if (!inWord) {
                count++;
                inWord = true;
            }
        } else {
            inWord = false;
        }
    }
    return count;
}

uint16_t wordLen(char* str, uint16_t word_index) {
    uint16_t word_count = 0;
    uint16_t length = 0;
    bool inWord = false;
    size_t len = strlen(str);
    
    for (size_t i = 0; i < len - 1; i++) {
        if (str[i] != ' ' && str[i] != '\t' && str[i] != '\n') {
            if (!inWord) {
                if (word_count == word_index) {
                    length = 1;
                } else {
                    word_count++;
                }
                inWord = true;
            } else if (word_count == word_index) {
                length++;
            }
        } else {
            if (inWord && word_count == word_index) {
                break;
            }
            inWord = false;
        }
    }
    return length;
}

void getWord(char* str, uint16_t idx, char* buf) {
    int current_word = 0;
    int i = 0;
    int output_index = 0;
    
    while (str[i] == ' ') {
        i++;
    }
    
    while (str[i] != '\0') {
        if (current_word == idx) {
            while (str[i] != ' ' && str[i] != '\0') {
                buf[output_index++] = str[i++];
            }
            buf[output_index] = '\0';
            return;
        }
        
        while (str[i] != ' ' && str[i] != '\0') {
            i++;
        }
        
        while (str[i] == ' ') {
            i++;
        }
        
        current_word++;
    }
    
    // Word not found
    buf[0] = '\0';
}

int string_to_int(const char *str) {
    int result = 0;
    int sign = 1; 

    // Handle negative sign if present
    if (*str == '-') {
        sign = -1;
        str++; 
    }

    // Iterate through each character of the string
    while (*str != '\0') {
        if (*str >= '0' && *str <= '9') {
            result = result * 10 + (*str - '0');
        } else {
            break;
        }
        str++; 
    }

    return sign * result;
}

void itoa(int value, char* str, int base) {
    char *ptr = str, *ptr1 = str, tmp_char;
    int tmp_value;

    if (value == 0) {
        *str++ = '0';
        *str = '\0';
        return;
    }

    int is_negative = 0;
    if (value < 0 && base == 10) {
        is_negative = 1;
        value = -value;
    }

    while (value) {
        tmp_value = value % base;
        *ptr++ = (tmp_value < 10) ? (tmp_value + '0') : (tmp_value - 10 + 'a');
        value /= base;
    }

    if (is_negative)
        *ptr++ = '-';

    *ptr-- = '\0';

    while (ptr1 < ptr) {
        tmp_char = *ptr;
        *ptr-- = *ptr1;
        *ptr1++ = tmp_char;
    }
}