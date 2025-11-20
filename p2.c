// Oliwia Tendyra (o.tendyra)
// Zofia Burek (z.burek)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <time.h>
#include <sys/utsname.h>
#include <sys/stat.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <errno.h>
#include <dirent.h>
#include <limits.h>
#include <ctype.h>
#include <sys/uio.h>
#include <ctype.h>
#include "my_shell.h"

#define MAX_OPEN_FILES 4096

static int dir_long = 0;    
static int dir_link = 0;    
static int dir_hidden = 0;  
static int dir_reca = 0;    
static int dir_recb = 0; 

static int of_fd[MAX_OPEN_FILES];
static char *of_name[MAX_OPEN_FILES];
static int of_flags[MAX_OPEN_FILES];
static int of_count = 0;

int g_ext_var1;
int g_ext_var2;
int g_ext_var3;
int g_ext_init1 = 10;
int g_ext_init2 = 20;
int g_ext_init3 = 30;
static int g_static_var1;
static int g_static_var2;
static int g_static_var3;
static int g_static_init1 = 100;
static int g_static_init2 = 200;
static int g_static_init3 = 300;

static void do_command(char **args);

static void freeFiles(void)
{
    for (int i = 0; i < MAX_OPEN_FILES; i++)
    {
        if (of_name[i])
        {
            free(of_name[i]);
            of_name[i] = NULL;
        }
        of_fd[i] = 0;
        of_flags[i] = 0;
    }
    of_count = 0;
}

static const char *showMode(int flags)
{
    static char txt[64];
    txt[0] = '\0';
    int acc = flags & O_ACCMODE;
    if (acc == O_RDONLY) strcat(txt, "ro");
    else if (acc == O_WRONLY) strcat(txt, "wo");
    else strcat(txt, "rw");
    if (flags & O_CREAT) strcat(txt, " cr");
    if (flags & O_APPEND) strcat(txt, " ap");
    if (flags & O_EXCL) strcat(txt, " ex");
    if (flags & O_TRUNC) strcat(txt, " tr");
    return txt;
}

static int parseModes(char **args, int start)
{
    int f = O_RDONLY;
    for (int i = start; args[i]; i++)
    {
        if (strcmp(args[i], "ro") == 0) f = (f & ~O_ACCMODE) | O_RDONLY;
        else if (strcmp(args[i], "rw") == 0) f = (f & ~O_ACCMODE) | O_RDWR;
        else if (strcmp(args[i], "wo") == 0) f = (f & ~O_ACCMODE) | O_WRONLY;
        else if (strcmp(args[i], "cr") == 0) f |= O_CREAT;
        else if (strcmp(args[i], "ap") == 0) f |= O_APPEND;
        else if (strcmp(args[i], "ex") == 0) f |= O_EXCL;
        else if (strcmp(args[i], "tr") == 0) f |= O_TRUNC;
    }
    return f;
}

static int isNumber(const char *s)
{
    if (!s || *s == '\0') return 0;
    for (const char *p = s; *p; ++p) if (*p < '0' || *p > '9') return 0;
    return 1;
}

static int parse_size_arg(const char *text, size_t *out)
{
    if (!text || !out) return 0;
    errno = 0;
    char *endptr = NULL;
    unsigned long long val = strtoull(text, &endptr, 0);
    if (errno != 0 || endptr == text || *endptr != '\0') return 0;
    *out = (size_t)val;
    return 1;
}

static int parse_address_arg(const char *text, void **out)
{
    if (!text || !out) return 0;
    size_t tmp = 0;
    if (!parse_size_arg(text, &tmp)) return 0;
    *out = (void *)(uintptr_t)tmp;
    return 1;
}

static int parse_key_arg(const char *text, key_t *out)
{
    if (!text || !out) return 0;
    errno = 0;
    char *endptr = NULL;
    long val = strtol(text, &endptr, 0);
    if (errno != 0 || endptr == text || *endptr != '\0') return 0;
    *out = (key_t)val;
    return 1;
}

static int parse_perm_string(const char *perm, int *prot_out, int *oflags_out)
{
    if (!perm || !*perm || !prot_out || !oflags_out) return 0;
    int prot = 0;
    int need_write = 0;

    for (const char *p = perm; *p; ++p)
    {
        char c = *p;
        if (c == 'r' || c == 'R')
            prot |= PROT_READ;
        else if (c == 'w' || c == 'W')
        {
            prot |= PROT_WRITE;
            need_write = 1;
        }
        else if (c == 'x' || c == 'X')
            prot |= PROT_EXEC;
        else if (c == '-')
            continue;
        else
            return 0;
    }
    if (prot == 0) return 0;
    *prot_out = prot;
    *oflags_out = need_write ? O_RDWR : O_RDONLY;
    return 1;
}

static int parse_byte_value(const char *text, unsigned char *out)
{
    if (!text || !out) return 0;
    if (strlen(text) == 1)
    {
        *out = (unsigned char)text[0];
        return 1;
    }
    size_t tmp = 0;
    if (!parse_size_arg(text, &tmp) || tmp > 0xFF)
        return 0;
    *out = (unsigned char)tmp;
    return 1;
}

static const char *describe_char(unsigned char c, char *buf, size_t bufsize)
{
    if (!buf || bufsize < 4) return "";
    if (c == '\n') snprintf(buf, bufsize, "'\\n'");
    else if (c == '\t') snprintf(buf, bufsize, "'\\t'");
    else if (c == '\r') snprintf(buf, bufsize, "'\\r'");
    else if (isprint(c)) snprintf(buf, bufsize, "'%c'", c);
    else snprintf(buf, bufsize, "' '");
    return buf;
}

static void recurse_function(int depth, int limit)
{
    static int static_array[1024];
    int auto_array[1024];
    printf("recurse depth=%d addr(auto)=%p addr(static)=%p addr(param)=%p\n",
           depth, (void *)auto_array, (void *)static_array, (void *)&limit);
    if (depth >= limit) return;
    recurse_function(depth + 1, limit);
}

static void mem_show_funcs(void)
{
    printf("Program functions:\n");
    printf("  shell_loop: %p\n", (void *)shell_loop);
    printf("  do_command: %p\n", (void *)do_command);
    printf("  memlist_print: %p\n", (void *)memlist_print);
    printf("Library functions:\n");
    printf("  printf: %p\n", (void *)printf);
    printf("  malloc: %p\n", (void *)malloc);
    printf("  strcpy: %p\n", (void *)strcpy);
}

static void mem_show_vars(void)
{
    int auto_var1 = 1;
    int auto_var2 = 2;
    int auto_var3 = 3;
    printf("External variables:\n");
    printf("  g_ext_var1: %p\n", (void *)&g_ext_var1);
    printf("  g_ext_var2: %p\n", (void *)&g_ext_var2);
    printf("  g_ext_var3: %p\n", (void *)&g_ext_var3);
    printf("External initialized variables:\n");
    printf("  g_ext_init1: %p\n", (void *)&g_ext_init1);
    printf("  g_ext_init2: %p\n", (void *)&g_ext_init2);
    printf("  g_ext_init3: %p\n", (void *)&g_ext_init3);
    printf("Static variables:\n");
    printf("  g_static_var1: %p\n", (void *)&g_static_var1);
    printf("  g_static_var2: %p\n", (void *)&g_static_var2);
    printf("  g_static_var3: %p\n", (void *)&g_static_var3);
    printf("Static initialized variables:\n");
    printf("  g_static_init1: %p\n", (void *)&g_static_init1);
    printf("  g_static_init2: %p\n", (void *)&g_static_init2);
    printf("  g_static_init3: %p\n", (void *)&g_static_init3);
    printf("Automatic variables:\n");
    printf("  auto_var1: %p\n", (void *)&auto_var1);
    printf("  auto_var2: %p\n", (void *)&auto_var2);
    printf("  auto_var3: %p\n", (void *)&auto_var3);
}

static void mem_show_blocks(void)
{
    memlist_print(MEM_BLOCK_MALLOC);
    memlist_print(MEM_BLOCK_SHARED);
    memlist_print(MEM_BLOCK_MMAP);
}

static void mem_show_pmap(void)
{
    pid_t pid = getpid();
#if defined(__APPLE__)
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "vmmap %d", pid);
    system(cmd);
#elif defined(__linux__)
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "pmap %d", pid);
    system(cmd);
#else
    printf("mem -pmap not supported on this platform.\n");
#endif
}

static void mem_show_all(void)
{
    mem_show_funcs();
    mem_show_vars();
    mem_show_blocks();
}

static int read_file_to_memory(const char *path, void *addr, size_t count)
{
    int fd = open(path, O_RDONLY);
    if (fd == -1)
    {
        perror("open");
        return -1;
    }
    ssize_t r = read(fd, addr, count);
    if (r == -1) perror("readfile");
    else printf("Read %zd bytes from %s\n", r, path);
    close(fd);
    return r == -1 ? -1 : 0;
}

static int write_memory_to_file(const char *path, void *addr, size_t count)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd == -1)
    {
        perror("open");
        return -1;
    }
    ssize_t w = write(fd, addr, count);
    if (w == -1) perror("writefile");
    else printf("Wrote %zd bytes to %s\n", w, path);
    close(fd);
    return w == -1 ? -1 : 0;
}

static void showOpen(void)
{
    int f0 = fcntl(0, F_GETFL); printf("  0: stdin (%s)\n", f0 == -1 ? "?" : showMode(f0));
    int f1 = fcntl(1, F_GETFL); printf("  1: stdout (%s)\n", f1 == -1 ? "?" : showMode(f1));
    int f2 = fcntl(2, F_GETFL); printf("  2: stderr (%s)\n", f2 == -1 ? "?" : showMode(f2));
    for (int i = 0; i < MAX_OPEN_FILES; i++)
    {
        if (of_name[i])
        {
            printf("%3d: %s (%s)\n", of_fd[i], of_name[i], showMode(of_flags[i]));
        }
    }
}

static void addOpen(int fd, const char *name, int flags)
{
    if (fd < 0) return;
    for (int i = 0; i < MAX_OPEN_FILES; i++)
    {
        if (!of_name[i])
        {
            of_fd[i] = fd;
            of_flags[i] = flags;
            of_name[i] = name ? strdup(name) : NULL;
            if (of_name[i] == NULL && name != NULL) perror("strdup");
            of_count++;
            return;
        }
    }
}

static void removeOpen(int fd)
{
    for (int i = 0; i < MAX_OPEN_FILES; i++)
    {
        if (of_name[i] && of_fd[i] == fd)
        {
            free(of_name[i]);
            of_name[i] = NULL;
            of_fd[i] = 0;
            of_flags[i] = 0;
            if (of_count > 0) of_count--;
            return;
        }
    }
}

static void delete_recursive(const char *path)
{
    struct stat st;
    if (lstat(path, &st) == -1) {
        perror(path);
        return;
    }

    if (S_ISDIR(st.st_mode)) {
        DIR *dir = opendir(path);
        if (!dir) {
            perror(path);
            return;
        }

        struct dirent *entry;
        while ((entry = readdir(dir))) {
            if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
                continue;
            }

            char full_path[PATH_MAX];
            snprintf(full_path, sizeof(full_path), "%s/%s", path, entry->d_name);
            delete_recursive(full_path);
        }
        closedir(dir);
        
        if (rmdir(path) == -1) {
            perror(path);
        }
    } else {
        if (unlink(path) == -1) {
            perror(path);
        }
    }
}

static void quitShell(int code)
{
    clear_history();
    freeFiles();
    memlist_clear_all();
    exit(code);
}

static void print_file_info(const char *path, const struct stat *st)
{
    if (dir_long) {
        char mode_str[11];
        mode_str[0] = S_ISDIR(st->st_mode) ? 'd' : '-';
        mode_str[1] = (st->st_mode & S_IRUSR) ? 'r' : '-';
        mode_str[2] = (st->st_mode & S_IWUSR) ? 'w' : '-';
        mode_str[3] = (st->st_mode & S_IXUSR) ? 'x' : '-';
        mode_str[4] = (st->st_mode & S_IRGRP) ? 'r' : '-';
        mode_str[5] = (st->st_mode & S_IWGRP) ? 'w' : '-';
        mode_str[6] = (st->st_mode & S_IXGRP) ? 'x' : '-';
        mode_str[7] = (st->st_mode & S_IROTH) ? 'r' : '-';
        mode_str[8] = (st->st_mode & S_IWOTH) ? 'w' : '-';
        mode_str[9] = (st->st_mode & S_IXOTH) ? 'x' : '-';
        mode_str[10] = '\0';
        
        char time_str[20];
        strftime(time_str, sizeof(time_str), "%Y-%m-%d %H:%M:%S", localtime(&st->st_mtime));
        
        printf("%s %5d %8lld %s %s\n", 
               mode_str, 
               (int)st->st_nlink, 
               (long long)st->st_size, 
               time_str, 
               path);
    } else {
        printf("%s %lld\n", path, (long long)st->st_size);
    }
}

static void list_directory(const char *path, int show_contents)
{
    struct stat st;
    if (lstat(path, &st) == -1) {
        perror(path);
        return;
    }

    if (S_ISDIR(st.st_mode) && show_contents) {
        DIR *dir = opendir(path);
        if (!dir) {
            perror(path);
            return;
        }

        if (strcmp(path, ".") != 0) {
            printf("\n%s:\n", path);
        }

        struct dirent *entry;
        struct dirent **entries = NULL;
        int entry_count = 0;
        
        while ((entry = readdir(dir))) {
            if (!dir_hidden && entry->d_name[0] == '.' && 
                strcmp(entry->d_name, ".") != 0 && 
                strcmp(entry->d_name, "..") != 0) {
                continue;
            }
            struct dirent **tmp = realloc(entries, (entry_count + 1) * sizeof(struct dirent *));
            if (!tmp)
            {
                perror("realloc");
                for (int j = 0; j < entry_count; j++) free(entries[j]);
                free(entries);
                closedir(dir);
                return;
            }
            entries = tmp;
            entries[entry_count] = malloc(sizeof(struct dirent));
            if (!entries[entry_count])
            {
                perror("malloc");
                for (int j = 0; j < entry_count; j++) free(entries[j]);
                free(entries);
                closedir(dir);
                return;
            }
            memcpy(entries[entry_count], entry, sizeof(struct dirent));
            entry_count++;
        }
        closedir(dir);

        for (int i = 0; i < entry_count; i++) {
            char full_path[PATH_MAX];
            snprintf(full_path, sizeof(full_path), "%s/%s", path, entries[i]->d_name);
            
            struct stat entry_st;
            if (lstat(full_path, &entry_st) == -1) {
                perror(full_path);
                continue;
            }

            if (dir_recb && S_ISDIR(entry_st.st_mode) && 
                strcmp(entries[i]->d_name, ".") != 0 && 
                strcmp(entries[i]->d_name, "..") != 0) {
                list_directory(full_path, 1);
            }

            if (S_ISLNK(entry_st.st_mode)) {
                if (!dir_link) {
                    print_file_info(entries[i]->d_name, &entry_st);
                } else {
                    char link_target[PATH_MAX];
                    ssize_t len = readlink(full_path, link_target, sizeof(link_target)-1);
                    if (len != -1) {
                        link_target[len] = '\0';
                        char with_arrow[PATH_MAX * 2];
                        snprintf(with_arrow, sizeof(with_arrow), "%s -> %s", entries[i]->d_name, link_target);
                        print_file_info(with_arrow, &entry_st);
                    } else {
                        print_file_info(entries[i]->d_name, &entry_st);
                    }
                }
            } else {
                print_file_info(entries[i]->d_name, &entry_st);
            }

            if (dir_reca && S_ISDIR(entry_st.st_mode) && 
                strcmp(entries[i]->d_name, ".") != 0 && 
                strcmp(entries[i]->d_name, "..") != 0) {
                list_directory(full_path, 1);
            }
        }

        for (int i = 0; i < entry_count; i++) {
            free(entries[i]);
        }
        free(entries);
    } else {
        print_file_info(path, &st);
    }
}

void shell_loop(void)
{
    char input[4096];
    char **args;
    while (1)
    {
        write(STDOUT_FILENO, "P0> ", 4);
        if (fgets(input, sizeof(input), stdin) == NULL)
        {
            write(STDOUT_FILENO, "\n", 1);
            quitShell(0);
        }
        args = parse_input(input);
        if (args[0])
        {
            if (!(strcmp(args[0], "historic") == 0 && args[1] != NULL))
            {
                add_history(input);
            }
            if (strcmp(args[0], "historic") == 0)
            {
                if (!args[1])
                {
                    print_history();
                }
                else if (strcmp(args[1], "-count") == 0)
                {
                    printf("History size: %d\n", history_size());
                }
                else if (strcmp(args[1], "-clear") == 0)
                {
                    clear_history();
                    printf("History cleared.\n");
                }
                else if (args[1][0] == '-' && args[1][1] != '\0')
                {
                    const char *num = args[1] + 1;
                    if (!isNumber(num))
                    {
                        printf("Use: historic -N (N>0)\n");
                    }
                    else
                    {
                        int n = atoi(num);
                        if (n <= 0) printf("Use: historic -N (N>0)\n");
                        else print_last_history(n);
                    }
                }
                else
                {
                    if (!isNumber(args[1]))
                    {
                        printf("Use: historic N (N>=0)\n");
                    }
                    else
                    {
                        int index = atoi(args[1]);
                        char *cmd = get_history(index);
                        if (!cmd)
                        {
                            printf("No such entry in history.\n");
                        }
                        else
                        {
                            char *line_copy = strdup(cmd);
                            if (!line_copy) perror("strdup");
                            else
                            {
                                char **args2 = parse_input(line_copy);
                                if (args2[0]) do_command(args2);
                                free_tokens(args2);
                                free(line_copy);
                            }
                        }
                    }
                }
            }
            else
            {
                do_command(args);
            }
        }
        free_tokens(args);
    }
}

static void do_command(char **args)
{
    if (strcmp(args[0], "exit") == 0 || strcmp(args[0], "quit") == 0 || strcmp(args[0], "bye") == 0)
    {
        quitShell(0);
    }
    else if (strcmp(args[0], "help") == 0)
    {
        if (args[1])
        {
            if (strcmp(args[1], "open") == 0)
            {
                printf("open file [modes] - open file with specified modes\n");
                printf("Modes:\n");
                printf("  ro - read only\n");
                printf("  wo - write only\n");
                printf("  rw - read and write\n");
                printf("  cr - create if not exists\n");
                printf("  ap - append mode\n");
                printf("  ex - exclusive create\n");
                printf("  tr - truncate\n");
            }
            else if (strcmp(args[1], "historic") == 0)
            {
                printf("historic          - show full command history\n");
                printf("historic N        - execute command number N from history\n");
                printf("historic -N       - show last N commands from history\n");
                printf("historic -count   - show number of commands in history\n");
                printf("historic -clear   - clear command history\n");
            }
            else if (strcmp(args[1], "create") == 0)
            {
                printf("create name       - create directory with given name\n");
                printf("create -f name    - create empty file with given name\n");
            }
            else if (strcmp(args[1], "setdirparams") == 0)
            {
                printf("setdirparams [options] - set directory listing parameters\n");
                printf("Options:\n");
                printf("  long|short     - long or short listing format\n");
                printf("  link|nolink    - show or hide symbolic links\n");
                printf("  hid|nohid      - show or hide hidden files\n");
                printf("  reca|recb|norec - recursive after|before|none\n");
            }
            else if (strcmp(args[1], "dir") == 0)
            {
                printf("dir [names...]    - show information about files/directories\n");
                printf("dir -d [names...] - show contents of directories\n");
            }
            else if (strcmp(args[1], "erase") == 0)
            {
                printf("erase names...    - delete files or empty directories\n");
            }
            else if (strcmp(args[1], "delrec") == 0)
            {
                printf("delrec names...   - recursively delete files and directories\n");
            }
            else if (strcmp(args[1], "lseek") == 0)
            {
                printf("lseek fd offset ref - set file position\n");
                printf("ref:\n");
                printf("  SEEK_SET - offset from start of file\n");
                printf("  SEEK_CUR - offset from current position\n");
                printf("  SEEK_END - offset from end of file\n");
            }
            else if (strcmp(args[1], "writestr") == 0)
            {
                printf("writestr fd string - write string to file descriptor\n");
                printf("Note: All arguments after fd are treated as string content\n");
            }
            else if (strcmp(args[1], "shared") == 0)
            {
                printf("shared               - list shared memory blocks\n");
                printf("shared -create key n - create shared block key,size\n");
                printf("shared key           - attach existing block\n");
                printf("shared -free key     - detach block with key\n");
                printf("shared -delkey key   - remove shared block from system\n");
            }
            else if (strcmp(args[1], "mmap") == 0)
            {
                printf("mmap file perm   - map file with perms (e.g. rwx)\n");
                printf("mmap -free file  - unmap previously mapped file\n");
                printf("mmap             - list mmap blocks\n");
            }
            else if (strcmp(args[1], "mem") == 0)
            {
                printf("mem -funcs       - show addresses of selected functions\n");
                printf("mem -vars        - show addresses of variables\n");
                printf("mem -blocks      - list tracked memory blocks\n");
                printf("mem -all         - funcs + vars + blocks\n");
                printf("mem -pmap        - run platform memory map tool\n");
            }
            else if (strcmp(args[1], "memfill") == 0)
            {
                printf("memfill addr count char - fill memory with byte value\n");
                printf("char can be single character or numeric value (e.g. 0x41)\n");
            }
            else if (strcmp(args[1], "memdump") == 0)
            {
                printf("memdump addr count - dump memory in hex with chars\n");
            }
            else if (strcmp(args[1], "readfile") == 0)
            {
                printf("readfile file addr count - read bytes from file into memory\n");
            }
            else if (strcmp(args[1], "writefile") == 0)
            {
                printf("writefile file addr count - write memory bytes to file\n");
            }
            else if (strcmp(args[1], "read") == 0)
            {
                printf("read fd addr count - read from descriptor into memory\n");
            }
            else if (strcmp(args[1], "write") == 0)
            {
                printf("write fd addr count - write memory bytes to descriptor\n");
            }
            else if (strcmp(args[1], "recurse") == 0)
            {
                printf("recurse n - call recursive demo function n times\n");
            }
            else if (strcmp(args[1], "malloc") == 0)
            {
                printf("malloc n           - allocate n bytes (tracked)\n");
                printf("malloc -free n     - free one malloc block of size n\n");
                printf("malloc             - list malloc blocks\n");
            }
            else
            {
                printf("No usage info for %s\n", args[1]);
            }
            return;
        }
        write(STDOUT_FILENO, "Available commands:\n", 19);
        write(STDOUT_FILENO, "  help [cmd]      - show help (with cmd shows detailed help)\n", 58);
        write(STDOUT_FILENO, "  authors [-l/-n] - show authors ([-l] logins, [-n] names)\n", 57);
        write(STDOUT_FILENO, "  getpid [-p]     - show process id ([-p] parent id)\n", 52);
        write(STDOUT_FILENO, "  chdir [dir]     - change current directory\n", 44);
        write(STDOUT_FILENO, "  getcwd          - show current directory\n", 41);
        write(STDOUT_FILENO, "  date [-d/-t]    - show date ([-d] date only, [-t] time only)\n", 63);
        write(STDOUT_FILENO, "  hour            - show current time\n", 37);
        write(STDOUT_FILENO, "  infosys         - show system information\n", 44);
        write(STDOUT_FILENO, "  historic [...]   - command history operations\n", 48);
        write(STDOUT_FILENO, "  open/close/dup  - file descriptor operations\n", 46);
        write(STDOUT_FILENO, "  create [-f] name - create file (-f) or directory\n", 51);
        write(STDOUT_FILENO, "  setdirparams [...] - set directory listing parameters\n", 56);
        write(STDOUT_FILENO, "  getdirparams    - show current listing parameters\n", 52);
        write(STDOUT_FILENO, "  dir [-d] [names] - list files/directories\n", 45);
        write(STDOUT_FILENO, "  erase names...   - delete files or empty directories\n", 54);
        write(STDOUT_FILENO, "  delrec names...  - delete files/directories recursively\n", 59);
        write(STDOUT_FILENO, "  lseek fd off ref - set file position\n", 39);
        write(STDOUT_FILENO, "  writestr fd str  - write string to file\n", 41);
        write(STDOUT_FILENO, "  malloc [...]     - manage malloc blocks\n", 41);
        write(STDOUT_FILENO, "  shared [...]     - manage shared memory\n", 41);
        write(STDOUT_FILENO, "  mmap [...]       - manage memory-mapped files\n", 48);
        write(STDOUT_FILENO, "  mem [...]        - memory diagnostics\n", 41);
        write(STDOUT_FILENO, "  memfill/memdump  - fill or inspect memory\n", 44);
        write(STDOUT_FILENO, "  readfile/writefile/read/write - memory/file IO\n", 49);
        write(STDOUT_FILENO, "  exit|quit|bye    - exit shell\n", 33);
    }
    else if (strcmp(args[0], "getpid") == 0)
    {
        if (args[1] && strcmp(args[1], "-p") == 0) printf("Parent PID: %d\n", getppid());
        else printf("My PID: %d\n", getpid());
    }
    else if (strcmp(args[0], "authors") == 0)
    {
        if (args[1] && strcmp(args[1], "-l") == 0) printf("o.tendyra\nz.burek\n");
        else if (args[1] && strcmp(args[1], "-n") == 0) printf("Oliwia Tendyra\nZofia Burek\n");
        else { printf("Oliwia Tendyra(o.tendyra)\n"); printf("Zofia Burek (z.burek)\n"); }
    }
    else if (strcmp(args[0], "chdir") == 0)
    {
        if (args[1]) { if (chdir(args[1]) != 0) perror("chdir"); }
        else {
            char cwd[1024];
            if (getcwd(cwd, sizeof(cwd))) printf("Current directory: %s\n", cwd);
            else perror("getcwd");
        }
    }
    else if (strcmp(args[0], "getcwd") == 0)
    {
        char cwd[1024];
        if (getcwd(cwd, sizeof(cwd))) printf("%s\n", cwd); else perror("getcwd");
    }
    else if (strcmp(args[0], "date") == 0)
    {
        time_t now = time(NULL);
        struct tm *t = localtime(&now);
        if (!t) perror("localtime");
        else if (args[1] && strcmp(args[1], "-d") == 0) printf("%02d/%02d/%04d\n", t->tm_mday, t->tm_mon + 1, t->tm_year + 1900);
        else if (args[1] && strcmp(args[1], "-t") == 0) printf("%02d:%02d:%02d\n", t->tm_hour, t->tm_min, t->tm_sec);
        else printf("%02d/%02d/%04d %02d:%02d:%02d\n", t->tm_mday, t->tm_mon + 1, t->tm_year + 1900, t->tm_hour, t->tm_min, t->tm_sec);
    }
    else if (strcmp(args[0], "hour") == 0)
    {
        time_t now = time(NULL); struct tm *t = localtime(&now);
        if (!t) perror("localtime"); else printf("%02d:%02d:%02d\n", t->tm_hour, t->tm_min, t->tm_sec);
    }
    else if (strcmp(args[0], "infosys") == 0)
    {
        struct utsname u; if (uname(&u) == -1) perror("uname");
        else { printf("System:  %s\n", u.sysname); printf("Node:    %s\n", u.nodename); printf("Release: %s\n", u.release); printf("Version: %s\n", u.version); printf("Machine: %s\n", u.machine); }
    }
    else if (strcmp(args[0], "open") == 0 || strcmp(args[0], "listopen") == 0)
    {
        if (!args[1] || strcmp(args[0], "listopen") == 0)
        {
            showOpen();
            return;
        }
        const char *path = args[1];
        int flags = parseModes(args, 2);
        int need_mode = (flags & O_CREAT) != 0;
        int fd = open(path, flags, need_mode ? 0644 : 0);
        if (fd == -1) { perror("open"); return; }
        addOpen(fd, path, flags);
        printf("Opened %s -> fd %d (%s)\n", path, fd, showMode(flags));
    }
    else if (strcmp(args[0], "malloc") == 0)
    {
        if (!args[1])
        {
            memlist_print(MEM_BLOCK_MALLOC);
            return;
        }
        if (strcmp(args[1], "-free") == 0)
        {
            if (!args[2])
            {
                printf("Use: malloc -free size\n");
                return;
            }
            size_t size = 0;
            if (!parse_size_arg(args[2], &size) || size == 0)
            {
                printf("Invalid size: %s\n", args[2]);
                return;
            }
            mem_block_t *block = memlist_find_by_size(MEM_BLOCK_MALLOC, size);
            if (!block)
            {
                printf("No malloc block of size %zu found.\n", size);
                return;
            }
            void *addr = block->addr;
            size_t block_size = block->size;
            if (addr) free(addr);
            memlist_remove_by_addr(addr);
            printf("Freed malloc block %p (%zu bytes)\n", addr, block_size);
            return;
        }
        size_t size = 0;
        if (!parse_size_arg(args[1], &size) || size == 0)
        {
            printf("Invalid size: %s\n", args[1]);
            return;
        }
        void *ptr = malloc(size);
        if (!ptr)
        {
            perror("malloc");
            return;
        }
        mem_block_t *block = memlist_add(MEM_BLOCK_MALLOC, ptr, size);
        if (!block)
        {
            printf("Failed to track malloc block.\n");
            free(ptr);
            return;
        }
        printf("Allocated %zu bytes at %p\n", size, ptr);
    }
    else if (strcmp(args[0], "free") == 0)
    {
        if (!args[1])
        {
            printf("Use: free address\n");
            return;
        }
        void *addr = NULL;
        if (!parse_address_arg(args[1], &addr))
        {
            printf("Invalid address: %s\n", args[1]);
            return;
        }
        mem_block_t *block = memlist_find_by_addr(addr);
        if (!block)
        {
            printf("No tracked block at %p\n", addr);
            return;
        }
        if (block->type == MEM_BLOCK_MALLOC)
        {
            free(block->addr);
            memlist_remove_by_addr(block->addr);
            printf("Freed malloc block at %p\n", addr);
        }
        else if (block->type == MEM_BLOCK_SHARED)
        {
            key_t key = block->shm_key;
            if (shmdt(block->addr) == -1)
            {
                perror("shmdt");
                return;
            }
            memlist_remove_by_addr(block->addr);
            printf("Detached shared block at %p (key %ld)\n", addr, (long)key);
        }
        else if (block->type == MEM_BLOCK_MMAP)
        {
            if (munmap(block->addr, block->size) == -1)
            {
                perror("munmap");
                return;
            }
            int fd = block->fd;
            const char *file = block->file_path;
            if (fd >= 0) close(fd);
            memlist_remove_by_addr(block->addr);
            printf("Unmapped file %s at %p\n", file[0] ? file : "<unknown>", addr);
        }
        else
        {
            printf("Block at %p is of type %d; free command not implemented yet.\n",
                   addr, block->type);
        }
    }
    else if (strcmp(args[0], "mmap") == 0)
    {
        if (!args[1])
        {
            memlist_print(MEM_BLOCK_MMAP);
            return;
        }

        if (strcmp(args[1], "-free") == 0)
        {
            if (!args[2])
            {
                printf("Use: mmap -free file\n");
                return;
            }
            mem_block_t *block = memlist_find_mmap_by_path(args[2]);
            if (!block)
            {
                printf("No mapped file %s\n", args[2]);
                return;
            }
            void *addr = block->addr;
            size_t size = block->size;
            int fd = block->fd;
            if (munmap(block->addr, block->size) == -1)
            {
                perror("munmap");
                return;
            }
            if (fd >= 0) close(fd);
            memlist_remove_by_addr(addr);
            printf("Unmapped %s (%zu bytes)\n", block->file_path, size);
            return;
        }
        else
        {
            const char *path = args[1];
            if (!args[2])
            {
                printf("Use: mmap file perms\n");
                return;
            }
            int prot = 0;
            int oflags = 0;
            if (!parse_perm_string(args[2], &prot, &oflags))
            {
                printf("Invalid perms string: %s (use combination of r w x)\n", args[2]);
                return;
            }
            int fd = open(path, oflags);
            if (fd == -1)
            {
                perror("open");
                return;
            }
            struct stat st;
            if (fstat(fd, &st) == -1)
            {
                perror("fstat");
                close(fd);
                return;
            }
            if (st.st_size == 0)
            {
                printf("File %s size is 0; cannot map.\n", path);
                close(fd);
                return;
            }
            void *addr = mmap(NULL, (size_t)st.st_size, prot, MAP_SHARED, fd, 0);
            if (addr == MAP_FAILED)
            {
                perror("mmap");
                close(fd);
                return;
            }
            mem_block_t *block = memlist_add(MEM_BLOCK_MMAP, addr, (size_t)st.st_size);
            if (!block)
            {
                printf("Failed to track mmap block.\n");
                munmap(addr, st.st_size);
                close(fd);
                return;
            }
            memlist_set_file_info(block, path, fd, prot);
            printf("Mapped %s (%zu bytes) at %p\n", path, (size_t)st.st_size, addr);
            return;
        }
    }
    else if (strcmp(args[0], "mem") == 0)
    {
        if (!args[1] || strcmp(args[1], "-all") == 0)
        {
            mem_show_all();
        }
        else if (strcmp(args[1], "-funcs") == 0)
        {
            mem_show_funcs();
        }
        else if (strcmp(args[1], "-vars") == 0)
        {
            mem_show_vars();
        }
        else if (strcmp(args[1], "-blocks") == 0)
        {
            mem_show_blocks();
        }
        else if (strcmp(args[1], "-pmap") == 0)
        {
            mem_show_pmap();
        }
        else
        {
            printf("Unknown mem option. Use -funcs|-vars|-blocks|-all|-pmap\n");
        }
    }
    else if (strcmp(args[0], "memfill") == 0)
    {
        if (!args[1] || !args[2] || !args[3])
        {
            printf("Use: memfill addr count char\n");
            return;
        }
        void *addr = NULL;
        size_t count = 0;
        unsigned char value = 0;
        if (!parse_address_arg(args[1], &addr))
        {
            printf("Invalid address: %s\n", args[1]);
            return;
        }
        if (!parse_size_arg(args[2], &count) || count == 0)
        {
            printf("Invalid count: %s\n", args[2]);
            return;
        }
        if (!parse_byte_value(args[3], &value))
        {
            printf("Invalid byte value: %s\n", args[3]);
            return;
        }
        unsigned char *ptr = addr;
        for (size_t i = 0; i < count; ++i)
            ptr[i] = value;
        printf("Filled %zu bytes at %p with 0x%02x\n", count, addr, value);
    }
    else if (strcmp(args[0], "memdump") == 0)
    {
        if (!args[1] || !args[2])
        {
            printf("Use: memdump addr count\n");
            return;
        }
        void *addr = NULL;
        size_t count = 0;
        if (!parse_address_arg(args[1], &addr))
        {
            printf("Invalid address: %s\n", args[1]);
            return;
        }
        if (!parse_size_arg(args[2], &count) || count == 0)
        {
            printf("Invalid count: %s\n", args[2]);
            return;
        }
        unsigned char *ptr = addr;
        char buf[8];
        for (size_t i = 0; i < count; ++i)
        {
            unsigned char byte = ptr[i];
            printf("%p: %02x %s\n", (void *)(ptr + i), byte, describe_char(byte, buf, sizeof(buf)));
        }
    }
    else if (strcmp(args[0], "recurse") == 0)
    {
        if (!args[1])
        {
            printf("Use: recurse n\n");
            return;
        }
        size_t count = 0;
        if (!parse_size_arg(args[1], &count) || count == 0)
        {
            printf("Invalid n: %s\n", args[1]);
            return;
        }
        recurse_function(1, (int)count);
    }
    else if (strcmp(args[0], "readfile") == 0)
    {
        if (!args[1] || !args[2] || !args[3])
        {
            printf("Use: readfile file addr count\n");
            return;
        }
        void *addr = NULL;
        size_t count = 0;
        if (!parse_address_arg(args[2], &addr) || !parse_size_arg(args[3], &count))
        {
            printf("Invalid addr/count\n");
            return;
        }
        read_file_to_memory(args[1], addr, count);
    }
    else if (strcmp(args[0], "writefile") == 0)
    {
        if (!args[1] || !args[2] || !args[3])
        {
            printf("Use: writefile file addr count\n");
            return;
        }
        void *addr = NULL;
        size_t count = 0;
        if (!parse_address_arg(args[2], &addr) || !parse_size_arg(args[3], &count))
        {
            printf("Invalid addr/count\n");
            return;
        }
        write_memory_to_file(args[1], addr, count);
    }
    else if (strcmp(args[0], "read") == 0)
    {
        if (!args[1] || !args[2] || !args[3])
        {
            printf("Use: read fd addr count\n");
            return;
        }
        int fd = atoi(args[1]);
        void *addr = NULL;
        size_t count = 0;
        if (!parse_address_arg(args[2], &addr) || !parse_size_arg(args[3], &count))
        {
            printf("Invalid addr/count\n");
            return;
        }
        ssize_t r = read(fd, addr, count);
        if (r == -1) perror("read");
        else printf("Read %zd bytes from fd %d\n", r, fd);
    }
    else if (strcmp(args[0], "write") == 0)
    {
        if (!args[1] || !args[2] || !args[3])
        {
            printf("Use: write fd addr count\n");
            return;
        }
        int fd = atoi(args[1]);
        void *addr = NULL;
        size_t count = 0;
        if (!parse_address_arg(args[2], &addr) || !parse_size_arg(args[3], &count))
        {
            printf("Invalid addr/count\n");
            return;
        }
        ssize_t w = write(fd, addr, count);
        if (w == -1) perror("write");
        else printf("Wrote %zd bytes to fd %d\n", w, fd);
    }
    else if (strcmp(args[0], "shared") == 0)
    {
        if (!args[1])
        {
            memlist_print(MEM_BLOCK_SHARED);
            return;
        }

        if (strcmp(args[1], "-create") == 0)
        {
            if (!args[2] || !args[3])
            {
                printf("Use: shared -create key size\n");
                return;
            }
            key_t key;
            size_t size;
            if (!parse_key_arg(args[2], &key))
            {
                printf("Invalid key: %s\n", args[2]);
                return;
            }
            if (!parse_size_arg(args[3], &size) || size == 0)
            {
                printf("Invalid size: %s\n", args[3]);
                return;
            }
            int shmid = shmget(key, size, IPC_CREAT | IPC_EXCL | 0666);
            if (shmid == -1)
            {
                perror("shmget");
                return;
            }
            void *addr = shmat(shmid, NULL, 0);
            if (addr == (void *)-1)
            {
                perror("shmat");
                shmctl(shmid, IPC_RMID, NULL);
                return;
            }
            mem_block_t *block = memlist_add(MEM_BLOCK_SHARED, addr, size);
            if (!block)
            {
                printf("Failed to track shared block.\n");
                shmdt(addr);
                shmctl(shmid, IPC_RMID, NULL);
                return;
            }
            memlist_set_shared_info(block, key);
            printf("Created shared block key=%ld size=%zu addr=%p\n", (long)key, size, addr);
            return;
        }
        else if (strcmp(args[1], "-free") == 0)
        {
            if (!args[2])
            {
                printf("Use: shared -free key\n");
                return;
            }
            key_t key;
            if (!parse_key_arg(args[2], &key))
            {
                printf("Invalid key: %s\n", args[2]);
                return;
            }
            mem_block_t *block = memlist_find_shared_by_key(key);
            if (!block)
            {
                printf("No shared block with key %ld attached.\n", (long)key);
                return;
            }
            void *addr = block->addr;
            if (shmdt(block->addr) == -1)
            {
                perror("shmdt");
                return;
            }
            memlist_remove_by_addr(block->addr);
            printf("Detached shared block key=%ld addr=%p\n", (long)key, addr);
            return;
        }
        else if (strcmp(args[1], "-delkey") == 0)
        {
            if (!args[2])
            {
                printf("Use: shared -delkey key\n");
                return;
            }
            key_t key;
            if (!parse_key_arg(args[2], &key))
            {
                printf("Invalid key: %s\n", args[2]);
                return;
            }
            int shmid = shmget(key, 0, 0666);
            if (shmid == -1)
            {
                perror("shmget");
                return;
            }
            if (shmctl(shmid, IPC_RMID, NULL) == -1)
            {
                perror("shmctl");
                return;
            }
            printf("Deleted shared key %ld from system\n", (long)key);
            return;
        }
        else
        {
            key_t key;
            if (!parse_key_arg(args[1], &key))
            {
                printf("Invalid key: %s\n", args[1]);
                return;
            }
            int shmid = shmget(key, 0, 0666);
            if (shmid == -1)
            {
                perror("shmget");
                return;
            }
            struct shmid_ds ds;
            if (shmctl(shmid, IPC_STAT, &ds) == -1)
            {
                perror("shmctl");
                return;
            }
            void *addr = shmat(shmid, NULL, 0);
            if (addr == (void *)-1)
            {
                perror("shmat");
                return;
            }
            mem_block_t *block = memlist_add(MEM_BLOCK_SHARED, addr, ds.shm_segsz);
            if (!block)
            {
                printf("Failed to track shared block.\n");
                shmdt(addr);
                return;
            }
            memlist_set_shared_info(block, key);
            printf("Attached shared block key=%ld size=%zu addr=%p\n",
                   (long)key, (size_t)ds.shm_segsz, addr);
            return;
        }
    }
    else if (strcmp(args[0], "close") == 0)
    {
        if (!args[1]) { printf("Use: close fd\n"); return; }
        int fd = atoi(args[1]);
        if (close(fd) == -1) { perror("close"); return; }
        removeOpen(fd);
    }
    else if (strcmp(args[0], "dup") == 0)
    {
        if (!args[1]) { printf("Use: dup fd\n"); return; }
        int oldfd = atoi(args[1]);
        int newfd = dup(oldfd);
        if (newfd == -1) { perror("dup"); return; }
        int fl = fcntl(newfd, F_GETFL);
        const char *base = NULL;
        for (int i = 0; i < MAX_OPEN_FILES; i++) if (of_name[i] && of_fd[i] == oldfd) { base = of_name[i]; break; }
        char buf[256];
        if (base) snprintf(buf, sizeof(buf), "%s (dup)", base); else snprintf(buf, sizeof(buf), "dup");
        addOpen(newfd, buf, fl == -1 ? O_RDONLY : fl);
        printf("Duplicated fd %d -> %d\n", oldfd, newfd);
    }
    else if (strcmp(args[0], "create") == 0)
    {
        if (!args[1]) {
            printf("Use: create [-f] name\n");
            return;
        }
        if (strcmp(args[1], "-f") == 0) {
            if (!args[2]) {
                printf("Use: create -f filename\n");
                return;
            }
            int fd = open(args[2], O_CREAT|O_WRONLY|O_EXCL, 0644);
            if (fd == -1) {
                perror("create");
                return;
            }
            close(fd);
        } else {
            if (mkdir(args[1], 0755) == -1) {
                perror("create");
                return;
            }
        }
    }
    else if (strcmp(args[0], "setdirparams") == 0)
    {
        if (!args[1]) {
            printf("Use: setdirparams [long|short] [link|nolink] [hid|nohid] [rec|norec]\n");
            return;
        }
        
        for (int i = 1; args[i]; i++) {
            if (strcmp(args[i], "long") == 0) dir_long = 1;
            else if (strcmp(args[i], "short") == 0) dir_long = 0;
            else if (strcmp(args[i], "link") == 0) dir_link = 1;
            else if (strcmp(args[i], "nolink") == 0) dir_link = 0;
            else if (strcmp(args[i], "hid") == 0) dir_hidden = 1;
            else if (strcmp(args[i], "nohid") == 0) dir_hidden = 0;
            else if (strcmp(args[i], "reca") == 0) { dir_reca = 1; dir_recb = 0; }
            else if (strcmp(args[i], "recb") == 0) { dir_reca = 0; dir_recb = 1; }
            else if (strcmp(args[i], "norec") == 0) { dir_reca = 0; dir_recb = 0; }
            else {
                printf("Unknown parameter: %s\n", args[i]);
                printf("Use: setdirparams [long|short] [link|nolink] [hid|nohid] [rec|norec]\n");
                return;
            }
        }
    }
    else if (strcmp(args[0], "getdirparams") == 0)
    {
        printf("Current directory listing parameters:\n");
        printf("  Format: %s\n", dir_long ? "long" : "short");
        printf("  Symbolic links: %s\n", dir_link ? "show" : "hide");
        printf("  Hidden files: %s\n", dir_hidden ? "show" : "hide");
        printf("  Recursion: %s\n", dir_reca ? "after" : (dir_recb ? "before" : "off"));
    }
    else if (strcmp(args[0], "dir") == 0)
    {
        int is_dir_only = 0;
        int start_idx = 1;

        if (args[1] && strcmp(args[1], "-d") == 0) {
            is_dir_only = 1;
            start_idx = 2;
        }

        if (!args[start_idx]) {
            if (is_dir_only) {
                struct stat st;
                if (stat(".", &st) == 0 && S_ISDIR(st.st_mode)) {
                    list_directory(".", 1); 
                }
            } else {
                list_directory(".", 0); 
            }
            return;
        }

        for (int i = start_idx; args[i]; i++) {
            struct stat st;
            if (stat(args[i], &st) == -1) {
                perror(args[i]);
                continue;
            }

            if (is_dir_only && S_ISDIR(st.st_mode)) {
                list_directory(args[i], 1); 
            } else {
                list_directory(args[i], 0); 
            }
        }
    }
    else if (strcmp(args[0], "erase") == 0)
    {
        if (!args[1]) {
            printf("Use: erase file1 [file2 ...]\n");
            return;
        }
        
        for (int i = 1; args[i]; i++) {
            if (unlink(args[i]) == -1) {
                if (rmdir(args[i]) == -1) {
                    perror(args[i]);
                }
            }
        }
    }
    else if (strcmp(args[0], "delrec") == 0)
    {
        if (!args[1]) {
            printf("Use: delrec file1 [file2 ...]\n");
            return;
        }
        
        for (int i = 1; args[i]; i++) {
            delete_recursive(args[i]);
        }
    }
    else if (strcmp(args[0], "lseek") == 0)
    {
        if (!args[1] || !args[2] || !args[3]) {
            printf("Use: lseek fd offset reference\n");
            printf("reference: SEEK_SET|SEEK_CUR|SEEK_END\n");
            return;
        }

        int fd = atoi(args[1]);
        off_t offset = atoll(args[2]);
        int whence;

        if (strcmp(args[3], "SEEK_SET") == 0) whence = SEEK_SET;
        else if (strcmp(args[3], "SEEK_CUR") == 0) whence = SEEK_CUR;
        else if (strcmp(args[3], "SEEK_END") == 0) whence = SEEK_END;
        else {
            printf("Invalid reference. Use: SEEK_SET, SEEK_CUR or SEEK_END\n");
            return;
        }

        off_t result = lseek(fd, offset, whence);
        if (result == -1) {
            perror("lseek");
            return;
        }
        printf("New position: %lld\n", (long long)result);
    }
    else if (strcmp(args[0], "writestr") == 0)
    {
        if (!args[1] || !args[2]) {
            printf("Use: writestr fd string\n");
            return;
        }

        int fd = atoi(args[1]);
        
        char full_str[4096] = "";
        for (int i = 2; args[i]; i++) {
            if (i > 2) strcat(full_str, " ");
            strcat(full_str, args[i]);
        }
        
        ssize_t len = strlen(full_str);
        
        ssize_t written = write(fd, full_str, len);
        if (written == -1) {
            perror("write");
            return;
        } else if (written < len) {
            printf("Warning: Only %zd of %zd bytes written\n", written, len);
        }
    }
    else
    {
        printf("Unknown command: %s\n", args[0]);
    }
}


int main(void)
{
    memlist_init();
    shell_loop();
    return 0;
}
