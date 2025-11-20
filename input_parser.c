#include "my_shell.h"
#include <string.h>

char **parse_input(char *input)
{
    int capacity = 16;
    int position = 0;
    char **tokens = malloc(capacity * sizeof(char *));
    char *token;

    if (!tokens)
    {
        perror("malloc");
        exit(EXIT_FAILURE);
    }

    token = strtok(input, " \t\r\n");
    while (token != NULL)
    {
        if (position + 1 >= capacity)
        {
            int new_capacity = capacity * 2;
            char **new_tokens = realloc(tokens, new_capacity * sizeof(char *));
            if (!new_tokens)
            {
                perror("realloc");
                for (int i = 0; i < position; i++) free(tokens[i]);
                free(tokens);
                exit(EXIT_FAILURE);
            }
            tokens = new_tokens;
            capacity = new_capacity;
        }

        tokens[position] = strdup(token);
        if (!tokens[position])
        {
            perror("malloc");
            for (int i = 0; i < position; i++) free(tokens[i]);
            free(tokens);
            exit(EXIT_FAILURE);
        }
        position++;

        token = strtok(NULL, " \t\r\n");
    }

    tokens[position] = NULL;
    return tokens;
}

void free_tokens(char **tokens)
{
    if (!tokens) return;

    for (int i = 0; tokens[i] != NULL; i++)
    {
        free(tokens[i]);
    }
    free(tokens);
}
