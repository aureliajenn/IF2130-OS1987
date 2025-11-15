#include "header/text/framebuffer.h"
#include "header/driver/kernel_text.h"
#include "header/stdlib/stdtype.h"

void putchar(char c, uint8_t color)
{
    framebuffer_put(c, color);
}

void puts_len(char* str, uint8_t strlen, uint8_t color){
        for(int i = 0; i < strlen; i++){
                putchar(str[i], color);
        }
}

void puts(char* str, uint8_t color)
{
    uint8_t i = 0;
    while (str[i] != '\0')
    {
        putchar(str[i], color);
        i++;
    }
}