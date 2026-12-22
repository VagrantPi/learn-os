#include "types.h"
#include "char_device.h"
#include "kprintf.h"
#include "memory.h"
#include "task.h"
#include "fat32.h"
#include "vfs.h"

/* 各子系統提供的查詢函式 */
uint64_t timer_jiffies(void);        /* drivers/timer_arm.c */

/* 讀一行(支援退格),存進 buf */
static void read_line(char *buf, int max)
{
        int len = 0;
        while (1) {
                int c = console->getc(console);
                if (c == '\r' || c == '\n') {
                        console->putc(console, '\n');
                        buf[len] = 0;
                        return;
                } else if ((c == 0x7F || c == '\b') && len > 0) {
                        len--;
                        kprintf("\b \b");        /* 退一格、蓋掉、再退一格 */
                } else if (c >= ' ' && len < max - 1) {
                        buf[len++] = (char)c;
                        console->putc(console, (char)c);   /* echo */
                }
        }
}

/* 把 line 切成 argv(以空白分隔),回傳 argc */
static int parse(char *line, char **argv, int maxargs)
{
        int argc = 0;
        while (*line && argc < maxargs) {
                while (*line == ' ') *line++ = 0;   /* 跳過並吃掉空白 */
                if (!*line) break;
                argv[argc++] = line;
                while (*line && *line != ' ') line++;
        }
        return argc;
}

/* 兩個字串完全相同(一路比到 '\0')才回傳 1 */
static int streq(const char *a, const char *b)
{
        while (*a && *a == *b) {
                a++;
                b++;
        }
        return *a == *b;
}

static int cmd_help(int argc, char **argv);

static int cmd_meminfo(int argc, char **argv)
{
        (void)argc; (void)argv;
        uint64_t free = page_free_count();
        kprintf("free pages: %lu (%lu KB)\n", free, (free * PAGE_SIZE) >> 10);
        return 0;
}

static int cmd_uptime(int argc, char **argv)
{
        (void)argc; (void)argv;
        uint64_t j = timer_jiffies();
        kprintf("uptime: %lu ticks (%lu sec)\n", j, j / 100);   /* 100Hz */
        return 0;
}

static int cmd_ps(int argc, char **argv) { (void)argc; (void)argv; sched_dump(); return 0; }
static int cmd_ls(int argc, char **argv) { (void)argc; (void)argv; fat32_list(); return 0; }

/* 透過模組 8 的 VFS 讀檔:shell 不需要知道底下是 FAT 還是別的檔案系統 */
static int cmd_cat(int argc, char **argv)
{
        if (argc < 2) { kprintf("usage: cat <file>\n"); return -1; }
        struct file *f = vfs_open(argv[1]);
        if (!f) { kprintf("no such file: %s\n", argv[1]); return -1; }
        char buf[128];
        int n;
        while ((n = vfs_read(f, buf, sizeof(buf) - 1)) > 0) {
                buf[n] = 0;
                kprintf("%s", buf);
        }
        vfs_close(f);
        return 0;
}

static int cmd_echo(int argc, char **argv)
{
        for (int i = 1; i < argc; i++)
                kprintf("%s ", argv[i]);
        kprintf("\n");
        return 0;
}

struct command {
        const char *name;
        int (*fn)(int, char **);
        const char *help;
};

static struct command commands[] = {
        { "help",    cmd_help,    "show this help" },
        { "meminfo", cmd_meminfo, "memory usage" },
        { "uptime",  cmd_uptime,  "time since boot" },
        { "ps",      cmd_ps,      "list tasks" },
        { "ls",      cmd_ls,      "list files" },
        { "cat",     cmd_cat,     "print a file" },
        { "echo",    cmd_echo,    "echo arguments" },
        { 0, 0, 0 },
};

static int cmd_help(int argc, char **argv)
{
        (void)argc; (void)argv;
        for (struct command *c = commands; c->name; c++) {
                /* 我們的 kprintf 不支援 %-8s 這種寬度,自己補空白對齊 */
                int len = 0;
                while (c->name[len]) len++;
                kprintf("  %s", c->name);
                for (; len < 8; len++)
                        kprintf(" ");
                kprintf(" - %s\n", c->help);
        }
        return 0;
}

void shell_run(void)
{
        char line[128];
        char *argv[16];
        kprintf("\nmyos shell. type 'help'.\n");
        while (1) {
                kprintf("myos> ");
                read_line(line, sizeof(line));
                int argc = parse(line, argv, 16);
                if (argc == 0)
                        continue;
                struct command *c;
                for (c = commands; c->name; c++) {
                        if (streq(c->name, argv[0])) {
                                c->fn(argc, argv);
                                break;
                        }
                }
                if (!c->name)
                        kprintf("unknown command: %s (try 'help')\n", argv[0]);
        }
}
