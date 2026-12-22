# 模組 9 — 整合:核心 Shell

> **本模組地圖**:這是收成的一站。我們把前八個模組的成果(UART 輸入、記憶體、task、VFS)全部串成一個**能敲指令的互動式 shell**。沒有什麼全新的硬核觀念,重點是**整合**與**體會各子系統如何協作** —— 你的小 OS 終於變成「一個能用的東西」。
>
> 上承:[模組 8 — 驅動框架 + VFS + FAT](./08-drivers-vfs-fat.md)。下接:[模組 10 — 延伸](./10-extensions.md)。

---

## 1. 學習目標

做完這個模組,你會:

- 把 UART、記憶體、排程、檔案系統整合成一個互動式 shell。
- 實作**指令解析**:讀一行、切成 argv、分派到對應處理函式。
- 寫出讓各子系統「自我報告」的指令:`meminfo`、`ps`、`uptime`、`ls`、`cat`。
- (挑戰)實作 `run`:從 SD 卡載入一支程式並在 EL0 執行(ELF 載入器雛形)。
- 得到一個可展示、可延伸的完整小型 OS。

---

## 2. 先備知識

前八個模組全部。這模組是它們的組裝,任何一環沒完成都會缺對應指令。

---

## 3. 核心概念:shell 是什麼

shell 其實很單純,就是一個永遠在跑的迴圈:
```
while (1) {
        印提示符 "myos> "
        讀一行輸入(靠模組 2 的 char_device getc + 行編輯)
        把這行切成指令與參數(argv)
        找到對應的處理函式,呼叫它
}
```
它把「使用者的文字」翻譯成「對核心各子系統的呼叫」。你之前做的每個子系統,現在都能透過一個指令被觸發、被觀察。

---

## 4. 動手做(一):讀一行 + 解析

`kernel/shell.c` 的開頭:
```c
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
```

---

## 5. 動手做(二):指令表(整合各子系統)

用一張「指令名 → 處理函式」的表分派,和你在模組 4/7 用過的「函式指標表」是同一個手法。

先在各子系統補上給 shell 查詢用的函式:

- `kernel/page_alloc.c`(並在 `memory.h` 宣告):
```c
/* 模組 9:給 shell 的 meminfo 用 */
uint64_t page_free_count(void)
{
        return free_count;
}
```
- `kernel/sched.c`(並在 `task.h` 宣告):
```c
/* 模組 9:給 shell 的 ps 用。印出 current 和 run queue 上的每個 task */
void sched_dump(void)
{
        static const char *const names[] = { "RUNNING", "READY", "ZOMBIE" };
        uint64_t flags = local_irq_save();     /* 走訪途中 run queue 不能被排程器改動 */
        kprintf("  PID  STATE\n");
        kprintf("  %d    %s  (current)\n", current->pid, names[current->state]);
        struct list_head *p;
        for (p = run_queue.next; p != &run_queue; p = p->next) {
                struct task *t = list_entry(p, struct task, run_list);
                kprintf("  %d    %s\n", t->pid, names[t->state]);
        }
        local_irq_restore(flags);
}
```
- `timer_jiffies()` 模組 4 的 `timer_arm.c` 已經有了。`ls` 用模組 8 的 `fat32_list()`,`cat` 用模組 8 的 VFS。

`shell.c` 接著寫:
```c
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

```

> 我們的 `kprintf` 只認得 `%s %d %u %x %p %ld %lu %lx`,不支援 `%-8s` 這種寬度(會原樣印出 `%-8s`),所以 `help` 自己補空白對齊。作業可以替 `kprintf` 加上寬度支援。

---

## 6. 動手做(三):主迴圈

比對指令名需要一個字串比較函式(核心沒有 `strcmp`,自己寫):
```c
/* 兩個字串完全相同(一路比到 '\0')才回傳 1 */
static int streq(const char *a, const char *b)
{
        while (*a && *a == *b) {
                a++;
                b++;
        }
        return *a == *b;
}

```

```c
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
```

把 `shell_run()` 當成一個 task 建立,它就和其他 task 一起被排程 —— shell 本身也是一個 task,這點很 Unix。

`kernel/kmain.c`:
```c
#include "types.h"
#include "char_device.h"
#include "kprintf.h"
#include "memory.h"
#include "irq.h"
#include "task.h"
#include "block_device.h"
#include "fat32.h"

struct char_device *uart_pl011_init(void);
void timer_init(unsigned int hz);
void mmu_init(void);
struct block_device *ramdisk_init(void);
void shell_run(void);

/* shell 本身也是一個被排程的 task */
static void shell_task(void *arg)
{
        (void)arg;
        shell_run();
}

/* 背景 task:一直在算,證明 shell 等你打字時,別的 task 照樣在跑(用 ps 看得到) */
static volatile uint64_t bg_count;
static void bg_worker(void *arg)
{
        (void)arg;
        while (1)
                bg_count++;
}

void kmain(void)
{
        struct char_device *uart = uart_pl011_init();
        console_set(uart);
        mem_init();
        mmu_init();
        if (fat32_mount(ramdisk_init()) < 0)
                kprintf("mount failed\n");

        sched_init();
        task_create(shell_task, NULL);
        task_create(bg_worker, NULL);

        timer_init(100);
        local_irq_enable();
        while (1)
                asm volatile("wfi");
}
```

Makefile 的 `SRCS_C` 加上 `kernel/shell.c`。

> **記得拿掉模組 4 的 `tick!` 輸出**:`timer_isr` 每 100 tick 印一行,會把你正在打的指令切斷。現在有 `uptime` 指令可以看時間了。

> **打字為什麼不會卡住整台機器?** `getc` 是忙等(一直問 UART 有沒有資料),但 shell 是一個會被計時器搶佔的 task,時間片用完就換 `bg_worker` 跑。`ps` 會看到兩個 task。作業可以把它改成「沒資料就睡、UART 中斷再叫醒」(模組 4 作業 4-3 + 模組 6 的 semaphore)。

---

## 7. 驗收里程碑

`make run` 後進入互動 shell(`make test` 會自動打字驗證):
```
myos shell. type 'help'.
myos> help
  help     - show this help
  meminfo  - memory usage
  uptime   - time since boot
  ps       - list tasks
  ls       - list files
  cat      - print a file
  echo     - echo arguments
myos> ls
  HELLO.TXT  40 bytes
  NUMBERS.TXT  1800 bytes
myos> cat hello.txt
Hello, this file lives on a FAT32 disk!
myos> meminfo
free pages: 240491 (961964 KB)
myos> uptime
uptime: 645 ticks (6 sec)
myos> ps
  PID  STATE
  1    RUNNING  (current)
  2    READY
myos> echo a  b   c
a b c 
myos> foo
unknown command: foo (try 'help')
myos>
```
**成功條件:每個指令都能正確觸發對應子系統並回報。** 到這裡,你擁有一個**能互動、能查狀態、能讀檔案、多工運作**的完整小型作業系統。這是可以拿去展示、寫進履歷的成果。

---

## 8. 動手做(四,挑戰):`run` —— 載入並執行一支程式

真正的 OS 能從磁碟載入程式執行。最小做法:把使用者程式編成 **ELF**,shell 的 `run` 指令從 FAT 讀出、解析 ELF 標頭、把各段載入到 EL0 位址空間、跳進 EL0 執行(接模組 7 的 `enter_el0`)。

```
run hello.elf:
  1. vfs_open + vfs_read 讀出 hello.elf 到記憶體
  2. 解析 ELF header:找進入點 e_entry、各 program header
  3. 依 program header 把 .text/.data 載到目標 VA(配頁、設頁表)
  4. 配一頁 user stack
  5. enter_el0(e_entry, stack_top)
```
這把模組 3(配記憶體)、7(EL0/頁表)、8(讀檔)全部用上,是驗收整合能力的好題目。

---

## 9. 常見坑與除錯

| 症狀 | 原因 | 解法 |
|---|---|---|
| 打字沒反應 | shell task 沒被排程,或 getc 阻塞排程 | 確認 shell 是 task、UART getc 不會卡死排程 |
| 退格把提示符也刪了 | 沒限制 `len > 0` | 檢查 `read_line` 邊界 |
| `cat` 印出亂碼 | buf 沒補 `\0`,或 FAT 讀取有誤 | 回模組 8 確認讀檔 |
| `ps` 印不出 task | `sched_dump` 沒走訪 run queue + current | 走訪時別忘了 current 本身 |
| 指令比對失敗 | `streq` 沒處理長度 | 確認完整比對到 `\0` |
| 打到一半被 `tick! jiffies=...` 切斷 | 模組 4 的 tick 輸出還在 | 從 `timer_isr` 拿掉 |
| `help` 印出 `%-8s` | `kprintf` 不支援寬度 | 自己補空白,或替 `kprintf` 加寬度 |
| 連結錯誤:`page_free_count`、`sched_dump` 未定義 | 這些查詢函式要自己補在各子系統 | 見第 5 節 |

---

## 10. 對映 Linux

- 你的 shell 是**核心內**的 shell(跑在 EL1)。真實系統的 shell(bash)是**使用者程式**,透過 syscall 與核心溝通。你的 `run` + ELF 載入,正是 Linux `execve()` 系統呼叫在做的事(`fs/exec.c`、`fs/binfmt_elf.c`)。
- 你的「指令表分派」和 Linux 的 syscall 表、驅動註冊表是同一個模式。
- **去看看**:`fs/binfmt_elf.c`(Linux 怎麼載入 ELF)、`init/main.c` 的 `run_init_process`(kernel 啟動後怎麼跑第一支使用者程式)。

---

## 11. 作業

### 作業 9-1(必做):完成 shell
整合出可用 shell,通過第 7 節里程碑,至少支援 `help/meminfo/uptime/ps/ls/cat/echo`。
**驗收**:所有指令正確運作。

### 作業 9-2(必做):加兩個你自己的指令
例如 `clear`(清畫面,送終端控制碼)、`hexdump <file>`、`kill <pid>`。
**驗收**:新指令可用,並在 `help` 列出。

### 作業 9-3(挑戰):`run` + ELF 載入
實作第 8 節的 `run`,從 FAT 載入一支 EL0 程式執行。
**驗收**:`run hello.elf` 印出該程式(經 syscall)的輸出。

### 作業 9-4(挑戰):命令歷史
用上下方向鍵(送 ANSI 跳脫序列)瀏覽最近幾筆指令。
**驗收**:上鍵能叫回上一筆指令。

---

## 12. 本模組檢查清單

- [ ] shell 主迴圈(讀行 → 解析 → 分派)完成
- [ ] 各指令正確觸發對應子系統(記憶體/task/檔案)
- [ ] shell 本身是一個被排程的 task
- [ ] 完成第 7 節互動里程碑
- [ ] (挑戰)`run` 能載入執行 EL0 程式
- [ ] 理解你的 shell 與 Linux `execve`/`init` 的對映

做完以上,前往 **[模組 10 — 延伸](./10-extensions.md)**。我們會實作 framebuffer,親眼證明「先不做 GUI 但預留的通用接口」現在只要實作一下就能接上圖形輸出 —— 你當初的抽象設計終於兌現。
