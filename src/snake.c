#include <stdint.h>
#include <stdbool.h>

#define WIDTH 40
#define HEIGHT 20
#define MAX_SNAKE_LENGTH 200

void do_syscall(uint32_t eax, uint32_t ebx, uint32_t ecx, uint32_t edx) {
    __asm__ volatile(
        "int $0x30"
        :
        : "a"(eax), "b"(ebx), "c"(ecx), "d"(edx)
        : "memory"
    );
}

void sys_clear_screen(void) {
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

static uint32_t rand_seed = 12345;

uint32_t rand(void) {
    rand_seed = (rand_seed * 1103515245 + 12345) & 0x7FFFFFFF;
    return rand_seed;
}

void srand(uint32_t seed) {
    rand_seed = seed;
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
bool game_quit;      // User pressed Q

void spawn_food(void) {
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

void init_game(void) {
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
    game_quit = false;
    spawn_food();
}

void draw_border(void) {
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

void draw_game(void) {
    for (int y = 1; y <= HEIGHT; y++) {
        sys_move_cursor(y, 1);
        for (int x = 0; x < WIDTH; x++) {
            sys_putchar(' ', 0x00);
        }
    }
    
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
    char score_label[] = "Score: ";
    sys_puts(score_label, strlen(score_label), 0x0F);
    
    char score_str[12];
    int_to_str(score, score_str);
    sys_puts(score_str, strlen(score_str), 0x0E);
    
    sys_puts("    ", 4, 0x00);
    
    sys_move_cursor(HEIGHT + 3, 0);
    char controls[] = "WASD=Move  Q=Quit";
    sys_puts(controls, strlen(controls), 0x07);
}

void process_input(void) {
    char input = 0;
    sys_get_keyboard(&input);
    
    if (input == 0) return;  // No key pressed
    
    switch (input) {
        case 'w':
        case 'W':
            if (dy != 1) { dx = 0; dy = -1; }  // Can't reverse
            break;
        case 's':
        case 'S':
            if (dy != -1) { dx = 0; dy = 1; }
            break;
        case 'a':
        case 'A':
            if (dx != 1) { dx = -1; dy = 0; }
            break;
        case 'd':
        case 'D':
            if (dx != -1) { dx = 1; dy = 0; }
            break;
        case 'q':
        case 'Q':
            game_quit = true;
            break;
    }
}

void update_game(void) {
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
    
    // Check food collision
    if (snake[0].x == food.x && snake[0].y == food.y) {
        score += 10;
        
        // Grow snake
        if (snake_length < MAX_SNAKE_LENGTH) {
            snake_length++;
        }
        
        // Spawn new food
        spawn_food();
    }
}

void delay(uint32_t count) {
    for (volatile uint32_t i = 0; i < count * 100000; i++);
}

void show_title_screen(void) {
    sys_clear_screen();
    
    sys_move_cursor(8, 15);
    char title[] = "=== SNAKE GAME ===";
    sys_puts(title, strlen(title), 0x0E);
    
    sys_move_cursor(10, 12);
    char desc[] = "Eat the food (*) to grow!";
    sys_puts(desc, strlen(desc), 0x07);
    
    sys_move_cursor(11, 12);
    char desc2[] = "Don't hit walls or yourself!";
    sys_puts(desc2, strlen(desc2), 0x07);
    
    sys_move_cursor(13, 10);
    char controls[] = "Controls: W=Up A=Left S=Down D=Right";
    sys_puts(controls, strlen(controls), 0x0B);
    
    sys_move_cursor(14, 10);
    char quit[] = "          Q=Quit";
    sys_puts(quit, strlen(quit), 0x0B);
    
    sys_move_cursor(16, 12);
    char start[] = "Press any key to start...";
    sys_puts(start, strlen(start), 0x0A);
    
    // Wait for keypress
    char key = 0;
    while (key == 0) {
        sys_get_keyboard(&key);
        delay(1);
    }
}

void show_game_over_screen(void) {
    sys_clear_screen();
    
    sys_move_cursor(10, 15);
    char go_text[] = "=== GAME OVER ===";
    sys_puts(go_text, strlen(go_text), 0x0C);
    
    sys_move_cursor(12, 15);
    char score_label[] = "Final Score: ";
    sys_puts(score_label, strlen(score_label), 0x0F);
    
    char score_str[12];
    int_to_str(score, score_str);
    sys_puts(score_str, strlen(score_str), 0x0E);
    
    sys_move_cursor(14, 12);
    char exit_msg[] = "Press any key to exit...";
    sys_puts(exit_msg, strlen(exit_msg), 0x07);
    
    // Wait for keypress
    char key = 0;
    while (key == 0) {
        sys_get_keyboard(&key);
        delay(1);
    }
}

int main(void) {
    show_title_screen();
    init_game();
    int init_delay = 300;
    int end_delay = 100;
    int step = 5;
    sys_clear_screen();
    draw_border();
    
    while (!game_over && !game_quit) {
        process_input();
        update_game();
        draw_game();
        int current_delay = init_delay - ((score / 10) * step);
        if (current_delay < end_delay) current_delay = end_delay;
        delay(current_delay);
    }
    
    if (game_over && !game_quit) {
        delay(100);
        show_game_over_screen();
    }
    
    sys_clear_screen();
    sys_move_cursor(0, 0);
    
    sys_exit_process(0);
    return 0;
}