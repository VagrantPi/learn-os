# 模組 6 — 同步原語 + 寫你的第一個 Linux 核心模組

> **本模組地圖**:模組 5 讓你親手製造了競態。這裡我們解決它:關中斷、spinlock、會睡眠的 mutex/semaphore。然後完成 ★ **里程碑 Y**:在真正的 Linux 上寫一個核心模組(LKM)—— 這是「看懂 kernel」通往「貢獻 kernel」最重要的一步。
>
> 上承:[模組 5 — 多工與排程](./05-scheduling.md)。下接:[模組 7 — 使用者/核心分離與 syscall](./07-syscall-mmu.md)。

---

## 1. 學習目標

做完這個模組,你會:

- 說清楚**競態(race condition)** 與**臨界區(critical section)** 的定義。
- 用三種層次保護共享資料:**關中斷**、**spinlock**、**會睡眠的 semaphore/mutex**。
- 理解 AArch64 的**原子操作**(load-exclusive / store-exclusive)。
- 知道各種鎖的**適用時機與代價**(何時該關中斷、何時該用會睡的鎖)。
- (★ 里程碑 Y)在真 Linux 上寫、編譯、載入、卸載一個**核心模組**,並看它印到 `dmesg`。

---

## 2. 先備知識

- [模組 5](./05-scheduling.md):搶佔式排程、`current`、`schedule()`、作業 5-3 製造的競態。
- [模組 4](./04-exceptions-irq-timer.md):`local_irq_disable/enable`。
- 一台能跑 Linux 的機器(真樹莓派 / Linux PC / 虛擬機),里程碑 Y 用。

---

## 3. 核心概念一:競態與臨界區

回顧模組 5 作業 5-3 的 bug:
```c
counter++;   /* 其實是三步:載入 → 加一 → 寫回 */
```
兩個 task 交錯執行這三步,就會漏加。問題根源:**這三步「不是一個不可分割的動作」**,中途可以被打斷。

- **臨界區(critical section)**:一段「同一時間只能有一個執行流進入」的程式碼(例如上面的 `counter++`)。
- **同步(synchronization)**:確保臨界區互斥執行的手段。

保護臨界區的方法有很多層,代價與適用場景不同。由簡到繁:

---

## 4. 方法一:關中斷(單核最簡解)

在單核 CPU 上,執行流被打斷的唯一原因是**中斷**(尤其計時器搶佔)。那麼進臨界區前**關中斷**、出來再開,就沒人能打斷你了。

這對函式你在模組 5 已經寫進 `include/irq.h` 了(`schedule()` 就靠它):
```c
/* 存目前中斷狀態、關中斷;還原時恢復原狀態(可巢狀) */
static inline uint64_t local_irq_save(void)
{
        uint64_t flags;
        asm volatile("mrs %0, daif\n\tmsr daifset, #2" : "=r"(flags) :: "memory");
        return flags;
}
static inline void local_irq_restore(uint64_t flags) { asm volatile("msr daif, %0" :: "r"(flags) : "memory"); }
```
> 不要在別的標頭再定義一次,否則兩個標頭同時被 include 時會「重複定義」編譯失敗。

用法:
```c
uint64_t f = local_irq_save();
counter++;                 /* 臨界區:不會被中斷打斷 */
local_irq_restore(f);
```

- **優點**:極簡、極快、單核完全正確。
- **缺點**:(1) 多核無效(別的核心照跑);(2) 關中斷期間系統對外界「聾」了,**臨界區必須極短**,否則影響即時性。

> **原則**:關中斷只用來保護「極短、不會睡眠」的臨界區。這也是 Linux 的原則。

---

## 5. 方法二:spinlock 與原子操作(多核用)

多核心時,關中斷保護不了其他核心。需要一個所有核心都看得到的「鎖旗標」,而且「檢查+搶佔旗標」本身必須是**原子的**(不可分割)。

### 原子操作:load-exclusive / store-exclusive

AArch64 提供 `ldxr`/`stxr`:`ldxr` 讀取並「標記獨佔」,`stxr` 只有在期間沒別人動過該位址時才成功。用它可以實作「測試並設定(test-and-set)」:

```
spin_lock(lock):
   1: ldaxr w1, [lock]     // 讀鎖(load-acquire exclusive)
      cbnz  w1, 1b          // 已被鎖 → 原地自旋等
      mov   w2, #1
      stxr  w3, w2, [lock]  // 試著把鎖設 1
      cbnz  w3, 1b          // 設定失敗(有人插隊)→ 重來
      ret
```

教學上可直接用編譯器內建的原子函式,先掌握語意:

`include/spinlock.h`:
```c
#ifndef _SPINLOCK_H
#define _SPINLOCK_H
#include "types.h"
#include "irq.h"                            /* local_irq_save/restore */

typedef struct { volatile int locked; } spinlock_t;

#define SPINLOCK_INIT { 0 }

static inline void spin_lock(spinlock_t *l)
{
        /* __atomic_exchange_n:原子地把 locked 設 1 並回傳舊值。
         * 舊值為 1 表示已被別人鎖住 → 自旋等待。 */
        while (__atomic_exchange_n(&l->locked, 1, __ATOMIC_ACQUIRE))
                asm volatile("wfe");        /* 省電自旋 */
}
static inline void spin_unlock(spinlock_t *l)
{
        __atomic_store_n(&l->locked, 0, __ATOMIC_RELEASE);
        asm volatile("sev");                /* 喚醒自旋等待的核心 */
}
#endif
```

> **spinlock 的代價**:等鎖時 CPU 在「空轉(spin)」,浪費算力。所以 spinlock 只適合「保護極短臨界區」。若臨界區可能長時間持有,自旋等待會浪費大量 CPU —— 那該用會睡眠的鎖(方法三)。
>
> **實務常見組合**:`spin_lock_irqsave` = 同時關中斷 + 拿 spinlock,兼顧「單核不被搶佔」與「多核互斥」。這正是 Linux 最常見的鎖用法。

---

## 6. 方法三:會睡眠的 semaphore / mutex

spinlock 空轉等待;若臨界區可能很久(例如等磁碟),更好的做法是:**拿不到鎖的 task 就去睡(讓出 CPU),等鎖釋放時再被喚醒**。這需要和排程器整合。

`include/semaphore.h`:
```c
#ifndef _SEMAPHORE_H
#define _SEMAPHORE_H
#include "list.h"
#include "spinlock.h"

struct semaphore {
        int count;
        spinlock_t lock;
        struct list_head wait_list;   /* 等待這個 semaphore 的 task */
};

void sem_init(struct semaphore *s, int count);
void sem_wait(struct semaphore *s);   /* P:count-- ;不足則睡 */
void sem_post(struct semaphore *s);   /* V:count++ ;喚醒一個等待者 */
#endif
```

`kernel/semaphore.c`(概念實作,需搭配模組 5 的 task 睡眠/喚醒):
```c
#include "semaphore.h"
#include "task.h"

void sem_init(struct semaphore *s, int count)
{
        s->count = count;
        s->lock = (spinlock_t)SPINLOCK_INIT;
        list_init(&s->wait_list);
}

void sem_wait(struct semaphore *s)
{
        uint64_t f = local_irq_save();
        spin_lock(&s->lock);
        while (s->count <= 0) {
                /* 把 current 掛到等待串列,狀態設為睡眠,讓出 CPU */
                list_add_tail(&current->run_list, &s->wait_list);
                current->state = TASK_ZOMBIE;   /* 教學:用一個「阻塞」狀態(可自定 TASK_BLOCKED) */
                spin_unlock(&s->lock);
                /* 注意:這裡**不要**先 local_irq_restore 再 schedule!
                 * 若在兩者之間被搶佔,別人的 sem_post 會把我們設回 READY 並放進 run queue,
                 * 接著我們自己呼叫 schedule() 時又會被放進 run queue 一次 → 同一個節點進串列兩次,串列損毀。
                 * 中斷關著直接 schedule() 是安全的:schedule 用 save/restore,切回來時再恢復。 */
                schedule();                     /* 睡:切給別人 */
                spin_lock(&s->lock);
        }
        s->count--;
        spin_unlock(&s->lock);
        local_irq_restore(f);
}

void sem_post(struct semaphore *s)
{
        uint64_t f = local_irq_save();
        spin_lock(&s->lock);
        s->count++;
        if (!list_empty(&s->wait_list)) {
                struct task *t = list_entry(s->wait_list.next, struct task, run_list);
                list_del(&t->run_list);
                t->state = TASK_READY;
                /* 放回 run queue(需要 sched.c 提供 enqueue) */
                extern void sched_enqueue(struct task *t);
                sched_enqueue(t);
        }
        spin_unlock(&s->lock);
        local_irq_restore(f);
}
```

`sem_post` 用到的 `sched_enqueue` 加在 `kernel/sched.c`(並在 `task.h` 宣告):
```c
/* 把一個被喚醒的 task 放回 run queue(呼叫者要先關中斷) */
void sched_enqueue(struct task *t)
{
        list_add_tail(&t->run_list, &run_queue);
}
```

> **mutex 是 count=1 的 semaphore**。這裡刻意用 `TASK_ZOMBIE` 佔位;正式做法應在模組 5 的 `enum task_state` 加一個 `TASK_BLOCKED`,並讓 `sched_enqueue` 把 task 放回 run queue。作業會請你補完。

### 三種鎖的取捨(重要觀念表)

| 機制 | 等待時 CPU | 多核有效 | 適用臨界區 |
|---|---|---|---|
| 關中斷 | 不釋放(但也沒別人跑) | ❌ 單核 | 極短、不睡眠 |
| spinlock | 空轉自旋 | ✅ | 短、不睡眠 |
| semaphore/mutex | 睡眠讓出 | ✅ | 可長、可能睡眠 |

**選錯的後果**:在中斷處理裡用會睡眠的鎖 → 系統掛掉(中斷不能睡);用 spinlock 保護長臨界區 → CPU 大量空轉。這些是 kernel 開發的經典錯誤,Linux 文件反覆強調。

---

## 7. 動手做:修好模組 5 的競態

把作業 5-3「拉長空窗」版的遞增用鎖保護,同時用 semaphore 做一個生產者-消費者,一次驗證兩種鎖。

`kernel/kmain.c`:
```c
#include "types.h"
#include "char_device.h"
#include "kprintf.h"
#include "memory.h"
#include "irq.h"
#include "task.h"
#include "spinlock.h"
#include "semaphore.h"

struct char_device *uart_pl011_init(void);
void timer_init(unsigned int hz);

/* ── 測試一:spinlock + 關中斷,修好模組 5 的競態 ── */
static volatile long counter;
static volatile int done;
static spinlock_t counter_lock = SPINLOCK_INIT;

static void inc_task(void *arg)
{
        (void)arg;
        for (int i = 0; i < 1000000; i++) {
                uint64_t f = local_irq_save();
                spin_lock(&counter_lock);
                long tmp = counter;                      /* 讀 */
                for (volatile int d = 0; d < 50; d++)
                        ;                                /* 和作業 5-3 一樣的空窗 */
                counter = tmp + 1;                       /* 寫:現在整段都在臨界區裡 */
                spin_unlock(&counter_lock);
                local_irq_restore(f);
        }
        done++;
}

/* ── 測試二:semaphore 生產者-消費者 ── */
static struct semaphore items;

static void consumer(void *arg)
{
        (void)arg;
        for (int i = 1; i <= 3; i++) {
                sem_wait(&items);                        /* 沒東西就睡,不佔 CPU */
                kprintf("consumer: got item %d\n", i);
        }
}

static void producer(void *arg)
{
        (void)arg;
        for (int i = 1; i <= 3; i++) {
                for (volatile int d = 0; d < 3000000; d++)
                        ;                                /* 假裝在做事 */
                kprintf("producer: make item %d\n", i);
                sem_post(&items);
        }
}

static void report(void *arg)
{
        (void)arg;
        while (done < 2)
                ;
        kprintf("counter = %ld (expected 2000000)\n", counter);
}

void kmain(void)
{
        struct char_device *uart = uart_pl011_init();
        console_set(uart);
        mem_init();
        sched_init();
        sem_init(&items, 0);
        kprintf("myos: synchronization test\n");

        task_create(consumer, NULL);
        task_create(producer, NULL);
        task_create(inc_task, NULL);
        task_create(inc_task, NULL);
        task_create(report, NULL);

        timer_init(100);
        local_irq_enable();
        while (1)
                asm volatile("wfi");
}
```

**驗收**:
- 兩個 task 各加一百萬次,最後 `counter = 2000000`,不再漏加(模組 5 同樣的程式不加鎖是 1000000)。
- `producer: make item N` 之後才出現 `consumer: got item N`,三輪都對得上;消費者等待期間不在 run queue 裡。

---

## 8. ★ 里程碑 Y:寫你的第一個 Linux 核心模組(LKM)

你已經懂中斷、排程、鎖了。現在跳進**真 Linux**,寫一個能載入的核心模組。這是「讀懂 kernel → 貢獻 kernel」之間最關鍵的踏腳石:第一次在真 kernel 的框架裡寫 C。

> 在**真樹莓派(Raspberry Pi OS)** 或任何 **Linux 機器**上做。需要安裝對應核心的標頭:
> `sudo apt install raspberrypi-kernel-headers`(樹莓派)或 `linux-headers-$(uname -r)`(一般發行版)。
>
> **沒有 Linux 機器(例如用 Mac)?** 用 `tools/lkm/run.sh <放 hello.c、myproc.c、Makefile 的目錄>`:它在 arm64 Ubuntu 的 Docker 容器裡裝核心與 headers 並編譯模組,再用**同一顆核心**在 `qemu-system-aarch64 -M virt` 開機,自動執行 `insmod` → `cat /proc/myos` → `rmmod` → `dmesg`。需要 Docker(或 OrbStack)。此時 Makefile 裡的 `$(shell uname -r)` 要換成容器裡裝的核心版本(腳本已處理,直接指定 `-C /lib/modules/<版本>/build`)。

### 8.1 一個印訊息的最小模組

`hello.c`:
```c
#include <linux/module.h>     /* 所有模組都要 */
#include <linux/kernel.h>
#include <linux/init.h>

/* 載入時呼叫(相當於模組的 main) */
static int __init hello_init(void)
{
        pr_info("myos-hello: loaded! (this is printk)\n");
        return 0;
}

/* 卸載時呼叫 */
static void __exit hello_exit(void)
{
        pr_info("myos-hello: unloaded. bye.\n");
}

module_init(hello_init);
module_exit(hello_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("your name");
MODULE_DESCRIPTION("My first Linux kernel module");
```

`Makefile`(Linux kbuild):
```makefile
obj-m += hello.o
all:
	make -C /lib/modules/$(shell uname -r)/build M=$(PWD) modules
clean:
	make -C /lib/modules/$(shell uname -r)/build M=$(PWD) clean
```

編譯、載入、觀察、卸載:
```bash
make
sudo insmod hello.ko          # 載入 → 觸發 hello_init
dmesg | tail                  # 看到 "myos-hello: loaded!"
lsmod | grep hello            # 確認已載入
sudo rmmod hello              # 卸載 → 觸發 hello_exit
dmesg | tail                  # 看到 "unloaded. bye."
```

**對照你自己的 OS**:`pr_info` 就是 Linux 版的 `kprintf`;`module_init` 就是「把這段程式掛進核心」。你在自己 OS 手動做的「初始化、註冊」,在 Linux 用巨集宣告即可。

### 8.2 進階:一個 `/proc` 項目(讀你的模組)

`myproc.c`(節錄核心部分):
```c
#include <linux/module.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>

static int show(struct seq_file *m, void *v)
{
        seq_printf(m, "hello from myos kernel module!\n");
        return 0;
}
static int open(struct inode *i, struct file *f) { return single_open(f, show, NULL); }

/* 注意:這就是模組 2 你設計的 char_device / file_operations 的真身! */
static const struct proc_ops pops = {
        .proc_open    = open,
        .proc_read    = seq_read,
        .proc_lseek   = seq_lseek,
        .proc_release = single_release,
};

static int __init m_init(void) { proc_create("myos", 0, NULL, &pops); return 0; }
static void __exit m_exit(void) { remove_proc_entry("myos", NULL); }
module_init(m_init); module_exit(m_exit);
MODULE_LICENSE("GPL");
```
載入後 `cat /proc/myos` 會印出你的訊息。**看到那個 `struct proc_ops` 裡的一堆函式指標了嗎?那就是模組 2 你親手設計的 `char_device` 的真實、完整版。** 你當初的抽象直覺是對的。

---

## 9. 常見坑與除錯

| 症狀 | 原因 | 解法 |
|---|---|---|
| 加了鎖還是漏加 | 鎖沒包住全部三步,或每個 task 用不同鎖 | 確認同一把鎖、包住整個 `counter++` |
| 用了會睡的鎖後系統掛住 | 在關中斷/中斷處理裡睡眠 | 中斷情境只能用關中斷或 spinlock |
| spin_lock 永久卡住 | 忘了 unlock,或巢狀自鎖 | 檢查 lock/unlock 成對;別重複拿同把鎖 |
| LKM `insmod` 報 version magic 不符 | 標頭版本與執行核心不符 | 裝對應 `uname -r` 的 headers |
| LKM 編譯找不到 build 目錄 | 沒裝 kernel headers | `apt install ...-headers` |
| `dmesg` 看不到訊息 | 權限或 log level | 用 `sudo dmesg`,`pr_info` 一般會顯示 |
| 編譯時出現 `warning: the compiler differs from the one used to build the kernel` | 發行版編核心用的 gcc 小版本和你的不同 | 只要主版本相同就可忽略,模組照常載入 |

---

## 10. 通用接口設計與對映 Linux

| 你的設計 | Linux 對應 |
|---|---|
| `local_irq_save/restore` | **同名**(`include/linux/irqflags.h`) |
| `spinlock_t` / `spin_lock` | **同名**(`include/linux/spinlock.h`) |
| `struct semaphore` / `sem_wait/post` | **同名** `down()/up()`(`kernel/locking/semaphore.c`) |
| mutex | **同名** `struct mutex` |
| LKM `module_init` | 你就是在用真的 Linux API 了 |

**去看看**:Bootlin Elixir 搜 `spin_lock`、`struct semaphore`、`down`/`up`。你會發現你剛做的三種鎖,Linux 全有同名版本。搜 `Documentation/kernel-hacking/locking.rst`(或 `locking/`)—— 那份文件講的「該用哪種鎖」和本模組第 6 節的取捨表是同一套原則。

---

## 11. 作業

### 作業 6-1(必做):三種鎖都實作
在你的 OS 實作關中斷、spinlock、semaphore,並用第 7 節方式證明競態被修好。
**驗收**:`counter == 2000000`;能說明三種鎖各自適用場景。

### 作業 6-2(必做):補完 `TASK_BLOCKED`
在模組 5 的 `enum task_state` 加 `TASK_BLOCKED`,讓 `sem_wait` 睡眠、`sem_post` 正確喚醒,並補 `sched_enqueue`。用「生產者-消費者」測試(一個 task 產、一個 task 用 semaphore 等)。
**驗收**:消費者在沒資料時不佔 CPU,有資料時被喚醒。

### 作業 6-3(★ 里程碑 Y,必做):寫並載入 LKM
在真 Linux(或用 `tools/lkm/run.sh` 在 QEMU 裡的 Linux)上完成 8.1 的 hello 模組,`insmod`/`rmmod`,擷取 `dmesg`。
**驗收**:`dmesg` 出現載入/卸載訊息;`lsmod` 看得到你的模組。

### 作業 6-4(挑戰):`/proc` 模組
完成 8.2 的 `/proc/myos`,並讓它印出「模組載入至今經過幾秒」(用 `jiffies`)。
**驗收**:`cat /proc/myos` 每次讀到的秒數會增加;寫下「這裡的 `proc_ops` 和我模組 2 的 `char_device` 有何對應」。

---

## 12. 本模組檢查清單

- [ ] 能定義競態與臨界區
- [ ] 會用關中斷、spinlock、semaphore,且知道各自代價
- [ ] 理解原子操作(ldxr/stxr)的作用
- [ ] 修好模組 5 的競態,`counter` 正確
- [ ] ★ 完成里程碑 Y:寫並載入一個 Linux 核心模組
- [ ] 領悟 `/proc` 的 `proc_ops` 就是你 `char_device` 的真身
- [ ] 看過 Linux 的 spinlock/semaphore 與 locking 文件

做完以上,前往 **[模組 7 — 使用者/核心分離與 syscall](./07-syscall-mmu.md)**。我們會建立「使用者程式不能直接碰硬體、必須透過系統呼叫請核心代勞」的保護機制,並初探 MMU 與虛擬記憶體 —— 這是現代 OS 安全性的地基。
