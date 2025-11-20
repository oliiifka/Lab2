#ifndef MY_SHELL_H
#define MY_SHELL_H

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#include <sys/types.h>
#include <limits.h>
#include <sys/ipc.h>

#define MAX_INPUT 1024

typedef enum
{
    MEM_BLOCK_MALLOC = 0,
    MEM_BLOCK_SHARED,
    MEM_BLOCK_MMAP
} mem_block_type_t;

typedef struct mem_block
{
    void *addr;
    size_t size;
    time_t timestamp;
    mem_block_type_t type;
    key_t shm_key;
    char file_path[PATH_MAX];
    int fd;
    int perms;
} mem_block_t;

// parser
char **parse_input(char *input);
void free_tokens(char **tokens);

// shell
void shell_loop(void);

// memory list
void memlist_init(void);
void memlist_clear_all(void);
mem_block_t *memlist_add(mem_block_type_t type, void *addr, size_t size);
mem_block_t *memlist_find_by_addr(void *addr);
mem_block_t *memlist_find_by_size(mem_block_type_t type, size_t size);
int memlist_remove_by_addr(void *addr);
void memlist_print(mem_block_type_t type);
void memlist_set_file_info(mem_block_t *block, const char *path, int fd, int perms);
void memlist_set_shared_info(mem_block_t *block, key_t key);
mem_block_t *memlist_find_shared_by_key(key_t key);
mem_block_t *memlist_find_mmap_by_path(const char *path);

// historia
void add_history(const char *command);
void print_history(void);
void print_last_history(int n);
int  history_size(void);
void clear_history(void);
char *get_history(int index);

#endif
