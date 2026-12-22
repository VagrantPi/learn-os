# 模組 3 — 記憶體管理與 list_head

> **本模組地圖**:到目前為止你只用了全域/區域變數。真正的核心要能「動態要一塊記憶體」。這裡我們先搞懂實體記憶體佈局,做出**頁框配置器**與 **`kmalloc/kfree`**,並引入 Linux 到處都在用的 **`list_head` / `container_of`** —— 這是日後讀 kernel 最重要的一把鑰匙。
>
> 上承:[模組 2 — UART 與 kprintf](./02-uart-kprintf.md)。下接:[模組 4 — 例外/中斷/計時器](./04-exceptions-irq-timer.md)。

---

## 1. 學習目標

做完這個模組,你會:

- 畫得出樹莓派的**實體記憶體佈局**,知道核心、堆疊、可用 RAM、週邊各在哪。
- 理解由簡到繁的三種配置器:**bump → 頁框(page frame)→ 堆積(heap / kmalloc)**。
- 實作**頁框配置器**(以 4KB 為單位分配實體記憶體)。
- 實作 **`kmalloc/kfree`**(任意大小的動態記憶體)。
- 掌握 **侵入式鏈結串列 `list_head`** 與 **`container_of`** 巨集 —— Linux 核心的基礎資料結構。
- 理解「碎片化(fragmentation)」與配置策略的取捨。

---

## 2. 先備知識

- [模組 1](./01-boot-and-blink.md):`linker.ld` 的 `__end` 符號(核心結束位址)、記憶體佈局概念。
- [模組 2](./02-uart-kprintf.md):`kprintf`(這模組要靠它觀察配置結果)。
- C 指標運算、`struct`、型別轉換要熟。

---

## 3. 為什麼需要記憶體管理(動機)

你現在能用的記憶體只有:編譯期就決定的全域變數、以及堆疊上的區域變數。但核心需要:

- 開一個新 task → 要一塊記憶體當它的堆疊(模組 5)。
- 建一個檔案的緩衝區 → 大小執行期才知道(模組 8)。
- 中斷處理要暫存資料 → 動態配置。

**這些都需要「執行期跟系統要一塊記憶體」的能力**,也就是 `malloc`。但沒有作業系統幫你,你要**自己管理整條實體記憶體**:哪些用了、哪些空著、要一塊時給哪一塊、還回來時怎麼記錄。這就是記憶體管理。

---

## 4. 核心概念一:實體記憶體佈局

樹莓派 3 有 1GB RAM。但不是整片都能隨便用:

```
 實體位址
 0x00000000 ┌────────────────────────┐
            │ (低位:向量、GPU 保留等) │
 0x00080000 ├────────────────────────┤ ← 我們的核心從這開始 (_start)
            │  kernel .text/.data/.bss│
 __end      ├────────────────────────┤ ← linker.ld 給的核心結束位址
            │                        │
            │   可自由分配的 RAM      │ ← 我們的配置器管理這一段
            │                        │
 0x3B400000 ├────────────────────────┤ ← (GPU 保留記憶體,由 config.txt 決定)
            │  GPU 保留               │
 0x3F000000 ├────────────────────────┤ ← PBASE:週邊暫存器(不是 RAM!)
            │  GPIO / UART / ...      │
 0x40000000 └────────────────────────┘
```

**關鍵**:
- 我們能自由分配的是 `__end`(核心結束)到 GPU 保留區之間這一大段。
- `0x3F000000` 起是**週邊暫存器,不是 RAM**,絕不能拿來當記憶體分配(會踩壞硬體控制)。
- 為教學簡化,我們先假設可用區為 `__end` 到某個安全上限(如 `0x3B000000`)。真實系統會用 device tree / mailbox 查詢實際 RAM 大小(模組 8、10 再談)。

`include/memory.h`:
```c
#ifndef _MEMORY_H
#define _MEMORY_H
#include "types.h"

#define PAGE_SIZE 4096UL

extern char __end[];                 /* linker.ld 提供:核心結束位址 */
#define MEM_TOP  0x3B000000UL        /* 可用 RAM 上限(教學簡化值) */

void   mem_init(void);
void  *page_alloc(void);             /* 配置一個 4KB 頁,回傳實體位址 */
void   page_free(void *p);
void  *kmalloc(size_t size);
void   kfree(void *p);

#endif
```

---

## 5. 核心概念二:最簡單的配置器 —— bump allocator

最陽春的配置器:維護一個「下一個可用位址」的指標,每次要 `n` bytes 就把指標往前推 `n`。

```c
/* 教學用:只配置、不釋放。理解「配置」的最小形式 */
static uintptr_t brk;                /* 下一個可用位址 */

void bump_init(void)
{
        brk = (uintptr_t)__end;      /* 從核心結束處開始 */
}

void *bump_alloc(size_t size)
{
        size = (size + 7) & ~7UL;    /* 8-byte 對齊 */
        void *p = (void *)brk;
        brk += size;
        return p;
}
```

- **優點**:極簡、極快。
- **缺點**:**不能釋放**。用過的空間永遠回不來。
- **用途**:很多真實核心(包括 Linux 早期開機)確實會用類似的「開機期配置器」,因為開機早期還沒有完整的記憶體管理,只需要一路往前配、開機完再切換到正式配置器。

> 我們保留 bump 當作「開機早期配置器」的概念示範,正式的動態配置用下面的頁框 + kmalloc。

---

## 6. 核心概念三:`list_head` 與 `container_of`(重點!)

要做「可釋放」的配置器,需要把空閒區塊**串成一個串列**。這裡引入 Linux 最核心的資料結構慣用法。

### 侵入式串列 vs 一般串列

一般人寫串列會這樣:
```c
struct node {
        int data;
        struct node *next;   /* 串列指標「內嵌」在資料結構裡,每種資料都要重寫一份 */
};
```

Linux 反過來:定義一個**通用的串列節點** `list_head`,把它**嵌進**任何想串起來的結構:

```c
struct list_head { struct list_head *next, *prev; };

struct my_thing {
        int data;
        struct list_head list;   /* 嵌一個通用節點進來 */
};
```

**好處**:一套串列操作函式(加入、刪除、走訪)可以用在**任何**結構上,不必為每種資料重寫。代價是:拿到 `list_head` 指標後,怎麼回推到外層的 `my_thing`?答案就是 `container_of`。

### `container_of`:從成員指標回推外層結構

```c
/* 已知 ptr 指向 type 結構裡名為 member 的成員,回推 type 結構的起始位址 */
#define container_of(ptr, type, member) \
        ((type *)((char *)(ptr) - offsetof(type, member)))
```

原理:一個成員在結構裡的偏移量是固定的(`offsetof`),所以「成員位址 - 偏移量 = 結構起始位址」。

```
   struct my_thing 在記憶體:
   ┌──────────┬──────────────┐
   │  data    │  list (next,prev) │
   └──────────┴──────────────┘
   ▲          ▲
   結構起始   list 成員(我們手上有這個指標)
              └── 減掉 offsetof(my_thing, list) 就回到結構起始
```

### 完整 `include/list.h`

```c
#ifndef _LIST_H
#define _LIST_H
#include "types.h"

#define offsetof(type, member) ((size_t)&((type *)0)->member)
#define container_of(ptr, type, member) \
        ((type *)((char *)(ptr) - offsetof(type, member)))

struct list_head {
        struct list_head *next, *prev;
};

/* 初始化成「指向自己」的空環狀串列 */
static inline void list_init(struct list_head *h)
{
        h->next = h;
        h->prev = h;
}

/* 在 prev 與 next 之間插入 n */
static inline void __list_add(struct list_head *n,
                              struct list_head *prev,
                              struct list_head *next)
{
        next->prev = n;
        n->next = next;
        n->prev = prev;
        prev->next = n;
}

/* 加到串列頭 */
static inline void list_add(struct list_head *n, struct list_head *head)
{
        __list_add(n, head, head->next);
}

/* 加到串列尾 */
static inline void list_add_tail(struct list_head *n, struct list_head *head)
{
        __list_add(n, head->prev, head);
}

/* 把 n 從串列移除 */
static inline void list_del(struct list_head *n)
{
        n->prev->next = n->next;
        n->next->prev = n->prev;
        n->next = n->prev = NULL;
}

static inline int list_empty(const struct list_head *h)
{
        return h->next == h;
}

/* 走訪:pos 依序指向每個節點 */
#define list_for_each(pos, head) \
        for (pos = (head)->next; pos != (head); pos = pos->next)

/* 取出外層結構 */
#define list_entry(ptr, type, member) container_of(ptr, type, member)

#endif
```

> **這份 `list.h` 幾乎就是 Linux `include/linux/list.h` 的縮小版**,連函式名(`list_add`、`list_del`、`list_for_each`)都刻意一致。學生現在把它學熟,日後讀 kernel 到處都是它,會非常有感。

---

## 7. 動手做:頁框配置器

把可用 RAM 切成一頁頁 4KB,用一個空閒串列管理。

`kernel/page_alloc.c`:
```c
#include "memory.h"
#include "list.h"
#include "kprintf.h"

/* 每個空閒頁的開頭直接放一個 list_head(反正這頁沒被用) */
struct free_page { struct list_head list; };

static struct list_head free_pages;
static uint64_t total_pages, free_count;

void mem_init(void)
{
        list_init(&free_pages);

        /* 從核心結束處(對齊到頁)開始,到 MEM_TOP,逐頁加入空閒串列 */
        uintptr_t start = ((uintptr_t)__end + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
        for (uintptr_t p = start; p + PAGE_SIZE <= MEM_TOP; p += PAGE_SIZE) {
                struct free_page *fp = (struct free_page *)p;
                list_add(&fp->list, &free_pages);
                total_pages++;
        }
        free_count = total_pages;
        kprintf("mem: %lu pages free (%lu MB)\n",
                total_pages, (total_pages * PAGE_SIZE) >> 20);
}

/* 配置一頁:從空閒串列拿一個下來 */
void *page_alloc(void)
{
        if (list_empty(&free_pages))
                return NULL;                 /* 記憶體用光 */
        struct list_head *n = free_pages.next;
        list_del(n);
        free_count--;
        return (void *)n;                    /* 頁的起始位址 */
}

/* 釋放一頁:放回空閒串列 */
void page_free(void *p)
{
        struct free_page *fp = (struct free_page *)p;
        list_add(&fp->list, &free_pages);
        free_count++;
}
```

> **巧思**:空閒頁本身沒被使用,所以我們直接**把 `list_head` 放在那頁的開頭**,不需額外的中繼資料陣列。這是真實核心也會用的技巧(免費的簿記空間)。

---

## 8. 動手做:`kmalloc / kfree`

頁框一次給 4KB,但常常只需要幾十 bytes。`kmalloc` 在頁之上做「任意大小」的分配。這裡用最好懂的**帶標頭的空閒串列(free list)** 版本。

`kernel/kmalloc.c`:
```c
#include "memory.h"
#include "list.h"

/* 每塊記憶體前面藏一個標頭,記錄大小,kfree 才知道還多少。
 * aligned(16):標頭本身 24 bytes,若不補齊,回傳給使用者的位址
 * (頁起點 + 24)只有 8-byte 對齊。補成 32 bytes 才真的 16-byte 對齊。 */
struct block {
        size_t size;              /* 使用者可用區的大小 */
        struct list_head list;    /* 串在空閒串列上(僅空閒時有效) */
} __attribute__((aligned(16)));

static struct list_head free_blocks;
static int inited;

static void heap_init(void)
{
        list_init(&free_blocks);
        inited = 1;
}

/* 跟頁框配置器要一頁,切成一個大 block 放進空閒串列 */
static void heap_grow(void)
{
        void *page = page_alloc();
        if (!page)
                return;
        struct block *b = (struct block *)page;
        b->size = PAGE_SIZE - sizeof(struct block);
        list_add(&b->list, &free_blocks);
}

void *kmalloc(size_t size)
{
        if (!inited)
                heap_init();
        size = (size + 15) & ~15UL;          /* 16-byte 對齊 */

        /* first-fit:找第一個夠大的空閒 block */
        struct list_head *pos;
        list_for_each(pos, &free_blocks) {
                struct block *b = list_entry(pos, struct block, list);
                if (b->size >= size) {
                        list_del(&b->list);
                        /* 回傳標頭後面的可用區 */
                        return (void *)((char *)b + sizeof(struct block));
                }
        }
        /* 沒有夠大的 → 跟頁框要更多再試一次 */
        heap_grow();
        list_for_each(pos, &free_blocks) {
                struct block *b = list_entry(pos, struct block, list);
                if (b->size >= size) {
                        list_del(&b->list);
                        return (void *)((char *)b + sizeof(struct block));
                }
        }
        return NULL;
}

void kfree(void *p)
{
        if (!p)
                return;
        /* 從使用者指標回推標頭,放回空閒串列 */
        struct block *b = (struct block *)((char *)p - sizeof(struct block));
        list_add(&b->list, &free_blocks);
}
```

> **這是教學版,刻意簡化**:沒有做「切割大塊」與「合併相鄰空閒塊(coalescing)」,所以會有碎片化。作業會請你改良。真實的 kmalloc(Linux 的 slab/slub 配置器)複雜得多,但核心思想 —— 「用串列管理空閒塊、first-fit/best-fit、對齊」—— 是一樣的。

---

## 9. 動手做:測試

`kernel/kmain.c`(加測試;開頭的 include 與模組 2 相同,不要漏掉):
```c
#include "types.h"
#include "char_device.h"
#include "kprintf.h"
#include "memory.h"

struct char_device *uart_pl011_init(void);

void kmain(void)
{
        struct char_device *uart = uart_pl011_init();
        console_set(uart);
        kprintf("myos: memory module test\n");

        mem_init();

        /* 頁框測試 */
        void *a = page_alloc();
        void *b = page_alloc();
        kprintf("page a=%p b=%p (diff=%ld)\n", a, b, (char *)a - (char *)b);
        page_free(a);
        page_free(b);

        /* kmalloc 測試 */
        char *s = kmalloc(64);
        for (int i = 0; i < 26; i++)
                s[i] = 'A' + i;
        s[26] = 0;
        kprintf("kmalloc str: %s\n", s);
        kprintf("kmalloc aligned16: %s\n",
                ((uintptr_t)s & 15) == 0 ? "yes" : "NO");
        kfree(s);

        /* 壓力測試:反覆配置/釋放不應崩 */
        for (int i = 0; i < 100000; i++) {
                void *p = kmalloc(32 + (i & 63));
                if (!p) { kprintf("OOM at %d\n", i); break; }
                kfree(p);
        }
        kprintf("stress test survived.\n");

        while (1) ;
}
```

---

## 10. 驗收里程碑

`make run` 應看到類似:
```
myos: memory module test
mem: NNNN pages free (NNN MB)
page a=0x... b=0x... (diff=4096)
kmalloc str: ABCDEFGHIJKLMNOPQRSTUVWXYZ
kmalloc aligned16: yes
stress test survived.
```
**成功條件**:兩頁位址相差 4096(一頁)、字串正確、回傳位址 16-byte 對齊、十萬次壓力測試不崩。

> 實測(QEMU raspi3b,`MEM_TOP = 0x3B000000`):`mem: 241535 pages free (943 MB)`,`page a=0x3afff000 b=0x3affe000`。`a` 比 `b` 高,因為 `mem_init` 用 `list_add` 從低位址往串列**頭**插,最後插入的(最高位址)最先被拿走。

---

## 11. 常見坑與除錯

| 症狀 | 原因 | 解法 |
|---|---|---|
| `mem_init` 印出 0 pages | `__end` 或 `MEM_TOP` 算錯,或方向反了 | 檢查對齊與迴圈條件 |
| 配置到的記憶體一寫就當機 | 分到週邊區(≥ 0x3F000000)或核心自身區 | 確認起點是對齊後的 `__end`、上限沒超過 RAM |
| `kfree` 後再 `kmalloc` 拿到怪指標 | 標頭偏移算錯 | 檢查 `+ sizeof(struct block)` 與 `- sizeof(struct block)` 成對 |
| 配置後不釋放、很快 OOM | 沒切割:每次 `kmalloc` 都吃掉一整頁(連 `kmalloc(32)` 也是) | 這是預期的教學缺陷,見作業 3-3 |
| `kmalloc` 大於約 4KB 回傳 NULL | 教學版一次只向頁框要一頁 | 大配置請直接用 `page_alloc`,或自行擴充成連續多頁 |
| 回傳位址沒有 16-byte 對齊 | 標頭大小不是 16 的倍數 | `struct block` 加 `__attribute__((aligned(16)))` |
| `container_of` 回推到錯位址 | `offsetof` 或成員名寫錯 | 用 `kprintf("%p", &thing.list)` 對照 |

> **除錯技巧**:寫一個 `heap_dump()` 走訪空閒串列,印出每塊的位址與大小。能「看見」配置器的內部狀態,是理解它的最快方式。

---

## 12. 通用接口設計與對映 Linux

| 你的設計 | Linux 對應 |
|---|---|
| `struct list_head` + `container_of` | **完全一樣**(`include/linux/list.h`) |
| `page_alloc/page_free` | `alloc_pages/__free_pages`(頁框配置器 / buddy system) |
| `kmalloc/kfree` | **同名** `kmalloc/kfree`(slab/slub 配置器) |
| 空閒串列 first-fit | Linux 用更進階的 buddy + slab |

**去看看**:
- Bootlin Elixir 搜 `list_head`(`include/linux/list.h`)—— 對照你的 `list.h`,你會發現函式名一模一樣,只是多了 RCU、批次操作等變體。
- 搜 `kmalloc` —— kernel 裡最常見的配置函式,你剛做了它的最小版。
- 搜 `container_of` —— 你會震驚它在 kernel 裡出現幾萬次。**今天學會它,是這門課對「讀懂 Linux」最直接的投資。**

---

## 13. 作業

### 作業 3-1(必做):完成配置器
實作 `list.h`、頁框配置器、`kmalloc/kfree`,通過第 10 節壓力測試。
**驗收**:里程碑全綠。

### 作業 3-2(必做):寫 `heap_dump()`
走訪空閒串列印出每塊 `位址 + 大小`,並在 `kmain` 配置幾塊、釋放一塊後呼叫它,觀察串列變化。
**驗收**:輸出正確反映當前空閒塊;能解釋你看到的變化。

### 作業 3-3(挑戰):改良 kmalloc
實作**切割(splitting)**:找到夠大的塊時,若剩餘空間足以再放一個標頭,就切成「用掉的」+「剩下的空閒塊」放回串列,避免小配置吃掉整頁。

> 提示:`kmalloc` 裡「找第一個夠大的塊」的迴圈出現了**兩次**(`heap_grow` 前後各一次)。先把它抽成一個 `static void *take_first_fit(size_t size)` 再加切割,否則很容易只改到第一個迴圈 —— 結果新長出來的頁照樣被整頁吃掉,實驗數字幾乎沒變。
注意:第 9 節的壓力測試每次都立刻 `kfree`,所以不論有沒有切割都不會 OOM,看不出差別。請改用下面這個「只配置、不釋放」的實驗來比較:
```c
long n = 0;
while (kmalloc(32))           /* 一直配置直到 OOM */
        n++;
kprintf("kmalloc(32) x %ld before OOM\n", n);
```
**驗收**:未切割時 `n` 等於頁數(實測 241535,每次都吃整頁);切割後 `n` 應增加約 64 倍(每頁可切出約 4096 / (32 標頭 + 32 資料) = 64 塊;參考解實測 15455892,在 QEMU 約需 1~2 分鐘跑完);用 `heap_dump` 佐證碎片減少。

### 作業 3-4(挑戰):合併(coalescing)
`kfree` 時檢查相鄰塊是否也空閒,若是則合併成大塊。(提示:需要記錄實體相鄰關係,可讓 block 標頭多存一個 `size` 並按位址排序串列。)
**驗收**:反覆配置大小交錯的塊再全部釋放後,能合併回大塊。

---

## 14. 本模組檢查清單

- [ ] 能畫出樹莓派實體記憶體佈局,知道哪段可用、哪段是週邊
- [ ] 理解 bump / 頁框 / heap 三種配置器的取捨
- [ ] **`list_head` 與 `container_of` 完全理解**(這是重點中的重點)
- [ ] 頁框配置器與 `kmalloc/kfree` 通過壓力測試
- [ ] 完成作業 3-2,能「看見」配置器內部狀態
- [ ] 看過 Linux 的 `list.h` 與 `kmalloc`,認得出對映

做完以上,前往 **[模組 4 — 例外/中斷/計時器](./04-exceptions-irq-timer.md)**。我們會讓系統能「回應事件」:設定例外向量表、處理計時器中斷,讓核心第一次有了「心跳」。這是全課難度的第一個高峰,也是 OS 從「一條路走到底」變成「能同時應付很多事」的轉捩點。
