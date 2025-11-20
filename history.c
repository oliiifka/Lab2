// history.c — banalna historia na tablicy stringów
#include "my_shell.h"
#include <string.h>

#define MAX_HISTORY 1000

static char *history[MAX_HISTORY];
static int history_count = 0;

void add_history(const char *command)
{
    if (!command) return;
    if (history_count >= MAX_HISTORY) return;
    history[history_count] = strdup(command);
    if (history[history_count]) history_count++;
}

void print_history(void)
{
    for (int i = 0; i < history_count; i++)
        printf("%d: %s", i, history[i]); // w `command` jest już '\n'
}

void print_last_history(int n)
{
    if (n > history_count) n = history_count;
    for (int i = history_count - n; i < history_count; i++)
        printf("%d: %s", i, history[i]);
}

int history_size(void)
{
    return history_count;
}

void clear_history(void)
{
    for (int i = 0; i < history_count; i++)
    {
        free(history[i]);
        history[i] = NULL;
    }
    history_count = 0;
}

char *get_history(int index)
{
    if (index < 0 || index >= history_count) return NULL;
    return history[index];
}
