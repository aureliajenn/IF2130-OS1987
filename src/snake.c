#include <stdint.h>
#include <stdbool.h>

#define WIDTH 40
#define HEIGHT 20
#define MAX_SNAKE_LENGTH 200

// Syscall wrapper
void do_syscall(uint32_t eax, uint32_t ebx, uint32_t ecx, uint32_t edx) {
    __asm__ volatile("mov %0, %%ebx" : : "r"(ebx));
    __asm__ volatile("mov %0, %%ecx" : : "r"(ecx));
    __asm__ volatile("mov %0, %%edx" : : "r"(edx));
    __asm__ volatile("mov %0, %%eax" : : "r"(eax));
    __asm__ volatile("int $0x30");
}

void sys_clear_screen() {
    do_syscall(9, 0, 0, 0);
}

void sys_move_cursor(uint32_t row, uint32_t col) {
    do_syscall(8, row, col, 0);
}

void sys_putchar(char c, uint32_t color) {
    do_syscall(5, (uint32_t)c, color, 0);
}

void sys_puts(char *str, uint32_t len, uint32_t color) {
    do_syscall(6, (uint32_t)str, len, color);
}

void sys_get_keyboard(char *buf) {
    do_syscall(4, (uint32_t)buf, 0, 0);
}

void sys_exit_process(int32_t exit_code) {
    do_syscall(10, (uint32_t)exit_code, 0, 0);
    while(1) __asm__("hlt");
}

uint32_t strlen(const char *str) {
    uint32_t len = 0;
    while (str[len] != '\0') len++;
    return len;
}

void int_to_str(uint32_t num, char *str) {
    if (num == 0) {
        str[0] = '0';
        str[1] = '\0';
        return;
    }
    
    char temp[12];
    int i = 0;
    while (num > 0) {
        temp[i++] = '0' + (num % 10);
        num /= 10;
    }
    
    int j = 0;
    for (int k = i - 1; k >= 0; k--) {
        str[j++] = temp[k];
    }
    str[j] = '\0';
}

uint32_t seed = 12345;

uint32_t rand() {
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    return seed;
}

typedef struct {
    int x;
    int y;
} Point;

Point snake[MAX_SNAKE_LENGTH];
int snake_length;
Point food;
int dx, dy;
int score;
bool game_over;

void init_game() {
    snake_length = 3;
    snake[0].x = WIDTH / 2;
    snake[0].y = HEIGHT / 2;
    snake[1].x = WIDTH / 2 - 1;
    snake[1].y = HEIGHT / 2;
    snake[2].x = WIDTH / 2 - 2;
    snake[2].y = HEIGHT / 2;
    
    dx = 1;
    dy = 0;
    score = 0;
    game_over = false;
    
    food.x = rand() % WIDTH;
    food.y = rand() % HEIGHT;
}

void draw_border() {
    sys_move_cursor(0, 0);
    for (int x = 0; x <= WIDTH + 1; x++) {
        sys_putchar('#', 0x08);
    }
    
    for (int y = 1; y <= HEIGHT; y++) {
        sys_move_cursor(y, 0);
        sys_putchar('#', 0x08);
        sys_move_cursor(y, WIDTH + 1);
        sys_putchar('#', 0x08);
    }
    
    sys_move_cursor(HEIGHT + 1, 0);
    for (int x = 0; x <= WIDTH + 1; x++) {
        sys_putchar('#', 0x08);
    }
}

void draw_game() {
    sys_clear_screen();
    draw_border();
    
    for (int i = 0; i < snake_length; i++) {
        sys_move_cursor(snake[i].y + 1, snake[i].x + 1);
        if (i == 0) {
            sys_putchar('O', 0x0A);
        } else {
            sys_putchar('o', 0x02);
        }
    }
    
    sys_move_cursor(food.y + 1, food.x + 1);
    sys_putchar('*', 0x0C);
    
    sys_move_cursor(HEIGHT + 2, 0);
    char score_text[] = "Score: ";
    sys_puts(score_text, strlen(score_text), 0x0F);
    char score_str[12];
    int_to_str(score, score_str);
    sys_puts(score_str, strlen(score_str), 0x0E);
    
    sys_move_cursor(HEIGHT + 3, 0);
    char controls[] = "Controls: W=Up A=Left S=Down D=Right Q=Quit";
    sys_puts(controls, strlen(controls), 0x07);
}

void update_game() {
    for (int i = snake_length - 1; i > 0; i--) {
        snake[i] = snake[i - 1];
    }
    
    snake[0].x += dx;
    snake[0].y += dy;
    
    if (snake[0].x < 0 || snake[0].x >= WIDTH || 
        snake[0].y < 0 || snake[0].y >= HEIGHT) {
        game_over = true;
        return;
    }
    
    for (int i = 1; i < snake_length; i++) {
        if (snake[0].x == snake[i].x && snake[0].y == snake[i].y) {
            game_over = true;
            return;
        }
    }
    
    if (snake[0].x == food.x && snake[0].y == food.y) {
        score += 10;
        if (snake_length < MAX_SNAKE_LENGTH) {
            snake_length++;
        }
        
        bool valid_pos = false;
        while (!valid_pos) {
            food.x = rand() % WIDTH;
            food.y = rand() % HEIGHT;
            
            valid_pos = true;
            for (int i = 0; i < snake_length; i++) {
                if (food.x == snake[i].x && food.y == snake[i].y) {
                    valid_pos = false;
                    break;
                }
            }
        }
    }
}

void delay(uint32_t count) {
    for (volatile uint32_t i = 0; i < count * 100000; i++);
}

int main(void) {
    init_game();
    
    sys_clear_screen();
    sys_move_cursor(10, 20);
    char title[] = "SNAKE GAME";
    sys_puts(title, strlen(title), 0x0E);
    
    sys_move_cursor(12, 15);
    char start[] = "Press any key to start...";
    sys_puts(start, strlen(start), 0x0A);
    
    char key;
    sys_get_keyboard(&key);
    
    int frame_count = 0;
    
    while (!game_over) {
        if (frame_count % 3 == 0) {
            char input = 0;
            sys_get_keyboard(&input);
            
            if (input == 'w' || input == 'W') {
                if (dy != 1) { dx = 0; dy = -1; }
            } else if (input == 's' || input == 'S') {
                if (dy != -1) { dx = 0; dy = 1; }
            } else if (input == 'a' || input == 'A') {
                if (dx != 1) { dx = -1; dy = 0; }
            } else if (input == 'd' || input == 'D') {
                if (dx != -1) { dx = 1; dy = 0; }
            } else if (input == 'q' || input == 'Q') {
                game_over = true;
            }
        }
        
        update_game();
        draw_game();
        delay(15);
        frame_count++;
    }
    
    sys_clear_screen();
    sys_move_cursor(10, 20);
    char game_over_text[] = "=== GAME OVER ===";
    sys_puts(game_over_text, strlen(game_over_text), 0x0C);
    
    sys_move_cursor(12, 18);
    char final_score[] = "Final Score: ";
    sys_puts(final_score, strlen(final_score), 0x0F);
    char score_str[12];
    int_to_str(score, score_str);
    sys_puts(score_str, strlen(score_str), 0x0E);
    
    sys_move_cursor(14, 15);
    char exit_msg[] = "Press any key to exit...";
    sys_puts(exit_msg, strlen(exit_msg), 0x07);
    
    sys_get_keyboard(&key);
    
    sys_exit_process(0);
    return 0;
}