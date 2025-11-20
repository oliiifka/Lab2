#include "my_shell.h"
#include <string.h>
#include <sys/shm.h>
#include <sys/mman.h>

typedef struct mem_node
{
    mem_block_t block;
    struct mem_node *next;
} mem_node_t;

static mem_node_t *mem_head = NULL;

static const char *mem_type_name(mem_block_type_t type)
{
    switch (type)
    {
        case MEM_BLOCK_MALLOC: return "malloc";
        case MEM_BLOCK_SHARED: return "shared";
        case MEM_BLOCK_MMAP:   return "mmap";
        default:               return "unknown";
    }
}

static void format_perm(int prot, char out[4])
{
    out[0] = (prot & PROT_READ)  ? 'r' : '-';
    out[1] = (prot & PROT_WRITE) ? 'w' : '-';
    out[2] = (prot & PROT_EXEC)  ? 'x' : '-';
    out[3] = '\0';
}

void memlist_init(void)
{
    mem_head = NULL;
}

static void free_node(mem_node_t *node)
{
    if (!node) return;
    free(node);
}

void memlist_clear_all(void)
{
    mem_node_t *cur = mem_head;
    while (cur)
    {
        mem_node_t *next = cur->next;
        if (cur->block.addr)
        {
            if (cur->block.type == MEM_BLOCK_MALLOC)
            {
                free(cur->block.addr);
            }
            else if (cur->block.type == MEM_BLOCK_SHARED)
            {
                shmdt(cur->block.addr);
            }
            else if (cur->block.type == MEM_BLOCK_MMAP)
            {
                munmap(cur->block.addr, cur->block.size);
                if (cur->block.fd >= 0) close(cur->block.fd);
            }
        }
        free_node(cur);
        cur = next;
    }
    mem_head = NULL;
}

mem_block_t *memlist_add(mem_block_type_t type, void *addr, size_t size)
{
    mem_node_t *node = calloc(1, sizeof(mem_node_t));
    if (!node) return NULL;

    node->block.addr = addr;
    node->block.size = size;
    node->block.timestamp = time(NULL);
    node->block.type = type;
    node->block.fd = -1;
    node->block.perms = 0;
    node->block.shm_key = (key_t)-1;
    node->block.file_path[0] = '\0';

    node->next = mem_head;
    mem_head = node;
    return &node->block;
}

mem_block_t *memlist_find_by_addr(void *addr)
{
    for (mem_node_t *cur = mem_head; cur; cur = cur->next)
    {
        if (cur->block.addr == addr) return &cur->block;
    }
    return NULL;
}

mem_block_t *memlist_find_by_size(mem_block_type_t type, size_t size)
{
    for (mem_node_t *cur = mem_head; cur; cur = cur->next)
    {
        if (cur->block.type == type && cur->block.size == size)
            return &cur->block;
    }
    return NULL;
}

int memlist_remove_by_addr(void *addr)
{
    mem_node_t *cur = mem_head;
    mem_node_t *prev = NULL;
    while (cur)
    {
        if (cur->block.addr == addr)
        {
            if (prev) prev->next = cur->next;
            else mem_head = cur->next;
            free_node(cur);
            return 1;
        }
        prev = cur;
        cur = cur->next;
    }
    return 0;
}

void memlist_print(mem_block_type_t type)
{
    printf("=== %s blocks ===\n", mem_type_name(type));
    for (mem_node_t *cur = mem_head; cur; cur = cur->next)
    {
        if (cur->block.type != type) continue;
        printf("addr=%p size=%zu time=%ld", cur->block.addr, cur->block.size, (long)cur->block.timestamp);
        if (type == MEM_BLOCK_SHARED)
            printf(" key=%ld", (long)cur->block.shm_key);
        if (type == MEM_BLOCK_MMAP)
        {
            char perm_txt[4];
            format_perm(cur->block.perms, perm_txt);
            printf(" file=%s fd=%d perms=%s", cur->block.file_path, cur->block.fd, perm_txt);
        }
        putchar('\n');
    }
}

void memlist_set_file_info(mem_block_t *block, const char *path, int fd, int perms)
{
    if (!block) return;
    block->fd = fd;
    block->perms = perms;
    if (path && *path)
    {
        strncpy(block->file_path, path, sizeof(block->file_path) - 1);
        block->file_path[sizeof(block->file_path) - 1] = '\0';
    }
    else
    {
        block->file_path[0] = '\0';
    }
}

void memlist_set_shared_info(mem_block_t *block, key_t key)
{
    if (!block) return;
    block->shm_key = key;
}

mem_block_t *memlist_find_shared_by_key(key_t key)
{
    for (mem_node_t *cur = mem_head; cur; cur = cur->next)
    {
        if (cur->block.type == MEM_BLOCK_SHARED && cur->block.shm_key == key)
            return &cur->block;
    }
    return NULL;
}

mem_block_t *memlist_find_mmap_by_path(const char *path)
{
    if (!path || !*path) return NULL;
    for (mem_node_t *cur = mem_head; cur; cur = cur->next)
    {
        if (cur->block.type == MEM_BLOCK_MMAP && strcmp(cur->block.file_path, path) == 0)
            return &cur->block;
    }
    return NULL;
}

