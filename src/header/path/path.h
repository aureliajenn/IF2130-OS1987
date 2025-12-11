#ifndef _PATH_H
#define _PATH_H

#include <stdint.h>
#include <stdbool.h>

#define MAX_PATH_ENTRIES 16
#define MAX_PATH_LENGTH 256
#define PATH_CONFIG_INODE 3 

typedef struct {
    char paths[MAX_PATH_ENTRIES][MAX_PATH_LENGTH];
    uint32_t count;
} PathEnvironment;

extern PathEnvironment global_path_env;
void path_init(void);
void path_load_from_disk(void);
void path_save_to_disk(void);
int8_t path_add(const char *directory);
int8_t path_remove(const char *directory);
void path_print(void);
char* path_resolve(const char *command, uint32_t cwd_inode);

#endif