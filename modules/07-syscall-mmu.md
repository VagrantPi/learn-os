# 模組 7 — 使用者/核心分離、系統呼叫與 MMU

> **本模組地圖**:到現在,所有程式都在 EL1、共用一個位址空間、能直接碰硬體 —— 這很危險。真正的 OS 讓使用者程式跑在**低權限的 EL0**、有**自己的虛擬位址空間**,想做特權操作只能透過**系統呼叫**請核心代勞。這裡我們建立這道保護牆:MMU(虛擬記憶體)+ syscall。這是全課最抽象的一關。
>
> 上承:[模組 6 — 同步原語](./06-synchronization.md)。下接:[模組 8 — 驅動框架 + VFS + FAT](./08-drivers-vfs-fat.md)。

---

## 1. 學習目標

做完這個模組,你會:

- 說清楚**為什麼要分離使用者/核心**(保護、隔離、穩定)。
- 理解 **MMU 與虛擬記憶體**:虛擬位址如何經頁表翻譯成實體位址。
- 設定 AArch64 的**頁表**並啟用 MMU(核心恆等映射 + 使用者獨立映射)。
- 理解 **EL0/EL1 切換**:如何讓一段程式碼降到 EL0 執行。
- 實作**系統呼叫**:`svc` 指令 → 同步例外 → `syscall_table` 分派 → 回到 EL0。
- 對照追蹤 Linux 的 `write()` 系統呼叫路徑。

---

## 2. 先備知識

- [模組 4](./04-exceptions-irq-timer.md):例外向量表(syscall 走 `Lower EL Synchronous`,即 `+0x400`)。
- [模組 3](./03-memory.md):`page_alloc`(頁表本身也要記憶體)。
- 心理準備:MMU 是本課最硬的觀念,分兩半吸收(先虛擬記憶體概念,再頁表細節)。

---

## 3. 核心概念一:為什麼要分離使用者與核心

目前你的系統,任何 task 都能:
- 直接寫 UART / GPIO 暫存器(碰硬體)。
- 讀寫任何記憶體位址(包括核心自己、別的 task)。

一個有 bug 的使用者程式就能搞垮整個系統、竊取別的程式資料。真實 OS 用兩道牆防止:

1. **特權分離**:使用者程式跑在 **EL0**,特權指令(改頁表、關中斷、碰某些暫存器)在 EL0 會觸發例外。想做這些事,只能呼叫核心(EL1)。
2. **位址空間隔離**:每個使用者程式有**自己的虛擬位址空間**,看不到也碰不到別人的、也碰不到核心的記憶體。這靠 **MMU** 實現。

---

## 4. 核心概念二:MMU 與虛擬記憶體

**MMU(Memory Management Unit)** 是 CPU 裡的硬體,負責把程式用的**虛擬位址(VA)** 翻譯成真正的**實體位址(PA)**。翻譯規則寫在**頁表(page table)** 裡,由核心設定。

```
   使用者程式看到的         MMU 查頁表         真正的 RAM
   虛擬位址 0x400000  ────翻譯────►  實體位址 0x1234000
   虛擬位址 0x400000  ────翻譯────►  (另一個程式的同一 VA 對到不同 PA)
```

**這解決了什麼**:
- **隔離**:程式 A 和 B 都用 VA `0x400000`,但頁表把它們對到**不同的實體頁**,彼此看不到對方。
- **保護**:頁表每一頁可標記權限(唯讀/可寫/可執行/EL0 能否存取)。使用者程式碰核心頁 → MMU 擋下 → 觸發例外。

### AArch64 頁表的樣子(4KB 粒度、4 層)

虛擬位址被切成幾段,每段當一層頁表的索引,一層層查下去,最後得到實體頁:

```
 48-bit VA:  [ L0 idx | L1 idx | L2 idx | L3 idx | page offset(12) ]
                 │        │        │        │
                 ▼        ▼        ▼        ▼
             L0 表 ──► L1 表 ──► L2 表 ──► L3 表 ──► 實體頁
```

- 有兩個頁表基底暫存器:**`TTBR0_EL1`**(低位址,給使用者)與 **`TTBR1_EL1`**(高位址,給核心)。以位址最高位決定用哪個 —— 這就是為什麼核心習慣住在高位址(如 `0xFFFF...`),使用者住低位址。
- 教學上我們可以簡化層數(用 2MB 大頁 block 減少層數),先讓 MMU 跑起來。
- **從哪一層開始查,由 `TCR_EL1.T0SZ` 決定**(VA 有效位數 = 64 − T0SZ)。4KB 粒度下:T0SZ=16 → 48-bit → 從 **L0** 開始;T0SZ=25 → 39-bit(512GB)→ 從 **L1** 開始。樹莓派 3 只有 1GB RAM,39-bit 綽綽有餘,所以我們用 T0SZ=25,少一層表。**`TTBR0_EL1` 指向的必須是「起始那一層」的表**,兩者不一致時 MMU 會把每一層都解讀錯。

---

## 5. 動手做(一):啟用 MMU(核心恆等映射)

第一步只求「MMU 開著、核心照常跑」。做法:建一個**恆等映射(identity map)** 的頁表(VA == PA),讓開 MMU 前後行為一致。

位址空間要涵蓋三塊,缺一塊都會出事:

| 範圍 | 是什麼 | 屬性 |
|---|---|---|
| `0x00000000` ~ `0x3EFFFFFF` | RAM(核心、堆疊、page_alloc 的頁) | normal |
| `0x3F000000` ~ `0x3FFFFFFF` | BCM2837 週邊(UART、GPIO、中斷控制器) | device |
| `0x40000000` ~ | **本地週邊**(模組 4 的計時器中斷路由 `0x40000040`、`CORE0_IRQ_SOURCE`) | device |

最後一塊最容易忘:它在 1GB 之外,只映射 0~1GB 的話,開 MMU 後 `timer_init` 一寫 `0x40000040` 就會 data abort(實測 `EC=0x25 FAR=0x40000040`)。

另外,第 7 節要讓 EL0 執行使用者程式,所以「核心的頁」和「使用者的頁」要能設不同權限。2MB 大塊太粗(核心和使用者程式都在第一個 2MB 裡),所以第一個 2MB 再用一張 **L3 表**細切成 4KB 頁:

```
 TTBR0_EL1 ─► L1 表 ─┬─ [0] ─► L2 表 ─┬─ [0] ─► L3 表(第一個 2MB,4KB 一格:核心頁 / 使用者頁)
                    │                ├─ [1..503] 2MB 大塊,normal(RAM)
                    │                └─ [504..511] 2MB 大塊,device(0x3F000000 起的週邊)
                    └─ [1] 1GB 大塊,device(0x40000000 本地週邊)
```

每個描述子的權限位元:

| 位元 | 名稱 | 意義 |
|---|---|---|
| bit 6 | AP[1] | 1 = EL0 也能**讀寫資料**;0 = 只有核心能 |
| bit 7 | AP[2] | 1 = 唯讀 |
| bit 53 | PXN | 1 = EL1(核心)不可執行 |
| bit 54 | UXN | 1 = EL0(使用者)不可執行 |

> **AP 管「資料存取」,UXN 才管「EL0 能不能執行」**。實測:使用者程式碼頁就算拿掉 AP[1],EL0 照樣能執行(只是不能讀它);加上 UXN 才會被擋(`EC=0x20` 指令 abort)。所以核心頁一定要設 UXN,否則使用者程式可以直接跳進核心的程式碼執行。

`linker.ld` 在 `.data` 後面加一段,把使用者程式獨立放在頁對齊的一區:
```
        /* 模組 7:使用者程式獨立成頁對齊的一區,頁表只開放這一區給 EL0 */
        . = ALIGN(4096);
        __user_start = .;
        .user.text : { *(.user.text*) *(.user.rodata*) }   /* EL0 可執行、唯讀 */
        . = ALIGN(4096);
        __user_data_start = .;
        .user.data : { *(.user.data*) }                     /* EL0 可讀寫(使用者堆疊) */
        . = ALIGN(4096);
        __user_end = .;
```

`kernel/mmu.c`:
```c
#include "types.h"
#include "memory.h"
#include "mmio.h"

/* 記憶體屬性:一般 RAM vs 裝置(不可快取、不可重排,給 MMIO) */
#define MAIR_DEVICE_nGnRnE 0x00
#define MAIR_NORMAL        0xFF
#define MAIR_VALUE ((MAIR_DEVICE_nGnRnE << 0) | (MAIR_NORMAL << 8))

/* 描述子(descriptor)旗標 */
#define PT_TABLE   0x3              /* L1/L2:指向下一層表 */
#define PT_BLOCK   0x1              /* L1:1GB 大塊;L2:2MB 大塊 */
#define PT_PAGE    0x3              /* L3:4KB 頁 */
#define PT_NORMAL  (1UL << 2)       /* AttrIndx=1 → MAIR 第 1 格 = normal */
#define PT_DEVICE  (0UL << 2)       /* AttrIndx=0 → MAIR 第 0 格 = device */
#define PT_AP_EL0  (1UL << 6)       /* AP[1]=1:EL0 也能存取 */
#define PT_AP_RO   (1UL << 7)       /* AP[2]=1:唯讀 */
#define PT_SH      (3UL << 8)       /* inner shareable */
#define PT_AF      (1UL << 10)      /* access flag,不設會 fault */
#define PT_PXN     (1UL << 53)      /* EL1 不可執行 */
#define PT_UXN     (1UL << 54)      /* EL0 不可執行 */

#define DEVICE_ATTR (PT_AF | PT_DEVICE | PT_PXN | PT_UXN)

/* T0SZ=25 → 虛擬位址 39 bits(512GB),查表從 L1 開始:L1 → L2 → L3 */
static uint64_t l1_table[512] __attribute__((aligned(4096)));
static uint64_t l2_table[512] __attribute__((aligned(4096)));  /* 0~1GB,每格 2MB */
static uint64_t l3_table[512] __attribute__((aligned(4096)));  /* 細切第一個 2MB,每格 4KB */

/* linker.ld 提供:使用者程式碼/資料的範圍 */
extern char __user_start[], __user_data_start[], __user_end[];

/* 第一個 2MB 裡(核心 + 使用者程式都在這)每一頁的權限 */
static uint64_t page_attr(uint64_t pa)
{
        uint64_t a = PT_PAGE | PT_AF | PT_SH | PT_NORMAL;

        if (pa >= (uint64_t)__user_start && pa < (uint64_t)__user_data_start)
                return a | PT_AP_EL0 | PT_AP_RO | PT_PXN;     /* 使用者程式碼:EL0 可執行、唯讀 */
        if (pa >= (uint64_t)__user_data_start && pa < (uint64_t)__user_end)
                return a | PT_AP_EL0 | PT_PXN | PT_UXN;       /* 使用者堆疊:EL0 可讀寫、不可執行 */
        return a | PT_UXN;                                    /* 其餘是核心的:EL0 碰不到 */
}

void mmu_init(void)
{
        /* L1[0] → L2(0~1GB);L1[1] = 1GB 裝置區塊(0x40000000:本地中斷控制器,計時器要用) */
        l1_table[0] = (uint64_t)l2_table | PT_TABLE;
        l1_table[1] = 0x40000000UL | PT_BLOCK | DEVICE_ATTR;

        /* L2[0] → L3(第一個 2MB 細切成 4KB 頁,才能分別設定核心頁與使用者頁) */
        l2_table[0] = (uint64_t)l3_table | PT_TABLE;
        for (int i = 0; i < 512; i++) {
                uint64_t pa = (uint64_t)i << 12;
                l3_table[i] = pa | page_attr(pa);
        }

        /* L2 其餘:2MB 大塊恆等映射;週邊區(>= PBASE)標成 device */
        for (int i = 1; i < 512; i++) {
                uint64_t pa = (uint64_t)i << 21;
                if (pa >= PBASE)
                        l2_table[i] = pa | PT_BLOCK | DEVICE_ATTR;
                else
                        l2_table[i] = pa | PT_BLOCK | PT_AF | PT_SH | PT_NORMAL | PT_UXN;
        }

        asm volatile("msr mair_el1, %0" :: "r"((uint64_t)MAIR_VALUE));

        uint64_t tcr = (25UL << 0)   /* T0SZ=25:39-bit VA,從 L1 開始查 */
                     | (3UL << 12)   /* SH0:inner shareable */
                     | (0UL << 14)   /* TG0:4KB granule */
                     | (1UL << 23);  /* EPD1:不用 TTBR1(高位址),關掉它的查表 */
        asm volatile("msr tcr_el1, %0" :: "r"(tcr));
        asm volatile("msr ttbr0_el1, %0" :: "r"((uint64_t)l1_table));

        asm volatile("dsb ish; tlbi vmalle1; dsb ish; isb");  /* 清掉舊的 TLB */
        uint64_t sctlr;
        asm volatile("mrs %0, sctlr_el1" : "=r"(sctlr));
        sctlr |= 1;                  /* M bit:啟用 MMU */
        asm volatile("msr sctlr_el1, %0; isb" :: "r"(sctlr));
}
```

> **和舊版教材的差異(舊版開 MMU 後計時器就不動了)**:舊版用 T0SZ=16(從 L0 開始查)卻把 L1 表放進 `TTBR0_EL1`,MMU 把整張表錯位解讀;湊巧 0~1GB 仍是恆等的,所以 UART 照常印字,但 `0x40000000` 被對到了 RAM 的 0 位址,計時器設定寫不進硬體,之後再也沒有 tick。**「能印字」不代表 MMU 設對了**,要連中斷一起驗。

> 這裡沒有打開資料快取(SCTLR.C),先求正確。MMU 的每個暫存器(TCR/MAIR/SCTLR)都對應 ARM 手冊一段,鼓勵對照手冊,培養讀規格的能力。完整的 per-process 位址空間是作業 7-5。

---

## 6. 核心概念三:系統呼叫的路徑

使用者程式(EL0)想印字,不能直接碰 UART(那是特權)。它改用 **`svc`(supervisor call)** 指令,主動觸發一個**同步例外**跳進 EL1,由核心代勞:

```
 EL0 使用者程式                     EL1 核心
 ───────────────                    ────────────
 x8 = 系統呼叫號 (1=write)
 x0,x1 = 參數
 svc #0   ───觸發同步例外───►  向量表 +0x400 (Lower EL Sync)
                                    │ 讀 ESR_EL1 確認是 SVC
                                    │ 依 x8 查 syscall_table
                                    │ 呼叫 sys_write(x0, x1)
                                    │ 把回傳值放 x0
                                    ◄── eret 回到 EL0 svc 的下一條
 (拿到回傳值繼續跑)
```

這就是**使用者和核心之間唯一的合法通道**。使用者能請求的每件事(印字、開檔、配記憶體)都對應一個系統呼叫號。

---

## 7. 動手做(二):系統呼叫

### trap frame 多存一個 `SP_EL0`

模組 4 的 `kernel_entry` 存了 x0~x30、ELR、SPSR,共 272 bytes,最後 8 bytes 還空著。EL0 用的是自己的堆疊指標 `SP_EL0`;有兩個以上使用者 task 時,別人會改掉它,所以也要存進 trap frame:

```asm
        mrs     x22, spsr_el1
        mrs     x23, sp_el0             /* 模組 7:使用者程式的堆疊 */
        stp     x30, x21, [sp, #16 * 15]
        stp     x22, x23, [sp, #16 * 16]   /* 原本是 str x22 */
```
`kernel_exit` 對稱地 `ldp x22, x23, [sp, #16 * 16]` 後多一行 `msr sp_el0, x23`。

### `kernel/syscall.c`
```c
#include "types.h"
#include "kprintf.h"
#include "char_device.h"
#include "task.h"

/* 系統呼叫表:對映 Linux 的 sys_call_table */
typedef long (*syscall_fn)(long, long, long);

static long sys_write(long fd, long buf, long len)
{
        (void)fd;
        /* 教學簡化:直接相信使用者給的指標。真正的 OS 要先檢查 buf 是不是使用者自己的記憶體
         * (Linux 的 copy_from_user),否則使用者可以騙核心印出核心的秘密 */
        const char *s = (const char *)buf;
        for (long i = 0; i < len; i++)
                console->putc(console, s[i]);
        return len;
}

static long sys_exit(long code, long a1, long a2)
{
        (void)a1; (void)a2;
        kprintf("user exited with code %ld\n", code);
        task_exit();                 /* 不會返回:這個 task 結束,換別人跑 */
        return 0;
}

#define NR_SYSCALLS 8
static syscall_fn syscall_table[NR_SYSCALLS] = {
        [1] = sys_write,
        [2] = sys_exit,
};

/* 由組語 el0_sync 呼叫:x0~x2 是參數,nr 是使用者放在 x8 的號碼 */
long do_syscall(long x0, long x1, long x2, long nr)
{
        if (nr <= 0 || nr >= NR_SYSCALLS || !syscall_table[nr]) {
                kprintf("bad syscall %ld\n", nr);
                return -1;
        }
        return syscall_table[nr](x0, x1, x2);
}

/* EL0 發生「不是 syscall」的同步例外(例如碰了沒權限的記憶體):殺掉這個 task,核心繼續跑 */
void el0_fault(uint64_t esr)
{
        uint64_t elr, far;
        asm volatile("mrs %0, elr_el1" : "=r"(elr));
        asm volatile("mrs %0, far_el1" : "=r"(far));
        kprintf("user fault: EC=0x%lx ELR=0x%lx FAR=0x%lx, killing task %d\n",
                esr >> 26, elr, far, current->pid);
        task_exit();
}
```

### `vectors.S` 的 `el0_sync`

依 trap frame 的佈局取出使用者的 x0、x1、x2、x8(每個暫存器 8 bytes:x0 在 `+0`、x1 在 `+8`、x2 在 `+16`、x8 在 `+64`):
```asm
el0_sync:
        kernel_entry
        mrs     x25, esr_el1          // 例外原因暫存器
        lsr     x24, x25, #26         // EC 欄位(bit 26-31)
        cmp     x24, #0x15            // 0x15 = SVC from AArch64
        b.ne    1f
        // 是 syscall:從 trap frame 取出使用者的 x0、x1、x2、x8
        ldp     x0, x1, [sp, #16 * 0] // x0、x1
        ldr     x2,     [sp, #16 * 1] // x2
        ldr     x3,     [sp, #16 * 4] // x8 = 系統呼叫號
        bl      do_syscall
        str     x0, [sp, #16 * 0]     // 回傳值寫回 trap frame 的 x0,eret 後使用者就拿到了
        kernel_exit
1:      mov     x0, x25               // 不是 syscall:把 ESR 交給 C 處理
        bl      el0_fault             // 不會返回
        kernel_exit
```

> 為什麼不直接用 x0~x2?`kernel_entry` 之後它們其實還是原值,但從 trap frame 讀才是「正規做法」:之後若在進 C 之前開中斷或呼叫別的函式,暫存器就不可靠了。Linux 也是把整個 `struct pt_regs` 交給 C。

### 動手做(三):降到 EL0 執行使用者程式

把一段程式碼「發射」到 EL0:設好 EL0 的堆疊、要跳的位址(`ELR_EL1`)、目標狀態(`SPSR_EL1` 設為 EL0),然後 `eret`。使用者程式碼與資料用 `section` 屬性放進第 5 節開放給 EL0 的那一區。

`kernel/user.c`:
```c
#include "types.h"
#include "memory.h"
#include "mmio.h"

/* 放進 .user.* section 的東西,頁表會開放給 EL0(見 mmu.c 的 page_attr) */
#define __user_text   __attribute__((section(".user.text"), noinline))
#define __user_rodata __attribute__((section(".user.rodata")))

static const char msg[] __user_rodata = "hello from EL0 via syscall!\n";

/* 使用者程式一:只能透過 syscall 做事 */
static void __user_text user_hello(void)
{
        /* x8=1(write),x0=fd,x1=buf,x2=len,svc #0 */
        asm volatile(
                "mov x8, #1\n"
                "mov x0, #1\n"
                "mov x1, %0\n"
                "mov x2, %1\n"
                "svc #0\n"
                :: "r"(msg), "r"(sizeof(msg) - 1) : "x0", "x1", "x2", "x8", "memory");
        asm volatile("mov x8, #2; mov x0, #0; svc #0");  /* exit(0) */
}

/* 使用者程式二:不守規矩,想直接寫 UART → 應該被 MMU 擋下 */
static void __user_text user_bad(void)
{
        *(volatile uint32_t *)(PBASE + 0x201000) = 'X';
        asm volatile("mov x8, #2; mov x0, #1; svc #0");  /* 走不到這裡 */
}

/* 每個使用者程式一頁堆疊,同樣放在 EL0 可存取的區域 */
static char user_stack[2][PAGE_SIZE]
        __attribute__((section(".user.data"), aligned(16)));

/* 降到 EL0 執行 fn:設好回去的位址、EL0 堆疊、目標狀態,然後 eret */
static void enter_el0(void (*fn)(void), void *user_sp)
{
        asm volatile(
                "msr daifset, #2\n"       /* 設定 ELR/SPSR 期間不能被中斷打斷 */
                "msr elr_el1, %0\n"       /* eret 要跳的位址 */
                "msr sp_el0, %1\n"        /* EL0 的堆疊 */
                "msr spsr_el1, xzr\n"     /* SPSR=0:EL0t、DAIF 全開(EL0 照樣收得到計時器中斷) */
                "eret\n"
                :: "r"(fn), "r"(user_sp));
        __builtin_unreachable();
}

static void (*const user_progs[])(void) = { user_hello, user_bad };

/* 給 task_create 用:arg 是第幾個使用者程式 */
void start_user(void *arg)
{
        long i = (long)arg;
        enter_el0(user_progs[i], user_stack[i] + PAGE_SIZE);
}
```

`kernel/kmain.c`(本模組的測試):
```c
#include "types.h"
#include "char_device.h"
#include "kprintf.h"
#include "memory.h"
#include "irq.h"
#include "task.h"

struct char_device *uart_pl011_init(void);
void timer_init(unsigned int hz);
void mmu_init(void);
void start_user(void *arg);          /* kernel/user.c:降到 EL0 跑第 arg 個使用者程式 */

/* 核心 task:證明使用者程式出錯被殺掉後,核心照常運作 */
static void watcher(void *arg)
{
        (void)arg;
        for (volatile long d = 0; d < 20000000; d++)
                ;
        kprintf("kernel: still alive after user fault\n");
}

void kmain(void)
{
        struct char_device *uart = uart_pl011_init();
        console_set(uart);
        mem_init();

        mmu_init();
        uint64_t sctlr;
        asm volatile("mrs %0, sctlr_el1" : "=r"(sctlr));
        kprintf("mmu: enabled (SCTLR_EL1.M=%lu)\n", sctlr & 1);   /* 能印出來 = UART(device)映射正確 */

        sched_init();
        kprintf("myos: syscall test\n");
        task_create(start_user, (void *)0);   /* user_hello:走 syscall 印字 */
        task_create(start_user, (void *)1);   /* user_bad:直接碰 UART,應被擋 */
        task_create(watcher, NULL);

        timer_init(100);                      /* tick 有在跑 = 0x40000000 本地中斷控制器映射正確 */
        local_irq_enable();
        while (1)
                asm volatile("wfi");
}
```

Makefile 的 `SRCS_C` 加上 `kernel/mmu.c kernel/syscall.c kernel/user.c`。模組 4 在 `irq.c` 留的 `sync_handler` 佔位函式已經沒人呼叫,可以刪掉。

---

## 8. 驗收里程碑

`make run-icount`(或 `make test`)後看到:
```
mmu: enabled (SCTLR_EL1.M=1)
myos: syscall test
timer: cntfrq=62500000, interval=625000 (100 Hz)
hello from EL0 via syscall!
user exited with code 0
task 1 exited
user fault: EC=0x24 ELR=0x8303c FAR=0x3f201000, killing task 2
task 2 exited
kernel: still alive after user fault
tick! ...
```
(`ELR` 的值依你的編譯結果而定。)

**成功條件**:
1. 跑在 **EL0** 的 `user_hello` 無法直接碰 UART,而是經 syscall 由核心印出。
2. 不守規矩的 `user_bad` 直接寫 UART → MMU 擋下(`EC=0x24` = 來自 EL0 的 data abort,`FAR` 就是它想寫的 UART 位址)→ 核心只殺掉它,自己照常運作。
3. `tick!` 繼續出現:開 MMU 後中斷仍然正常。

**這代表保護牆立起來了。**

---

## 9. 常見坑與除錯

| 症狀 | 原因 | 解法 |
|---|---|---|
| 開 MMU 瞬間當機 | 頁表沒涵蓋核心自己的位址,或屬性錯 | 確認恆等映射蓋住 0~1GB、AF bit 有設 |
| MMIO 開 MMU 後失效 | 週邊區沒標成 device 記憶體 | `>= PBASE` 的頁要用 device 屬性 |
| `svc` 後跳到 unhandled | ESR 判斷錯,或向量入口接錯 | 確認 EC==0x15、走 `Lower EL Sync` |
| syscall 參數是垃圾 | trap frame 取 x0~x8 的偏移錯 | 對照 `kernel_entry` 佈局逐一核對 |
| `eret` 到 EL0 就當 | SPSR 或 ELR 沒設對、user stack 沒映射 | 檢查 SPSR=EL0t、ELR=fn、堆疊可存取 |
| EL0 程式能直接碰硬體 | 該頁權限沒限制 EL0,或還沒隔離位址空間 | 進階:給 user 獨立頁表、限制權限 |
| 開 MMU 後還能印字,但計時器不再 tick | `T0SZ` 和 `TTBR0` 指的表層級不一致;或 `0x40000000` 沒映射 | T0SZ=25 配 L1 表;L1[1] 映射本地週邊 |
| `timer_init` 時 `EC=0x25 FAR=0x40000040` | 本地週邊(1GB 之外)沒映射 | 加 L1[1] 的 1GB device 區塊 |
| `eret` 後立刻 `EC=0x20` | 使用者程式碼頁設了 UXN,或程式不在 `.user.text` | 檢查 `page_attr` 與 `__user_start` 位址 |
| 使用者程式能跳進核心程式碼執行 | 核心頁沒設 UXN(AP 只管資料存取,不管執行) | 核心頁一律加 `PT_UXN` |
| `sys_exit` 之後當機或跑到奇怪位址 | exit 後又 `schedule()` 回到使用者程式,它從函式尾端「掉出去」 | exit 要呼叫 `task_exit()`,讓這個 task 永遠不再被排程 |

> **除錯技巧**:MMU/例外 bug 最難查。善用 GDB:`info registers` 看 `esr_el1`(例外原因)、`far_el1`(出錯的位址)、`elr_el1`(出錯的指令位址)。ARM 手冊查 ESR 的 EC 編碼,能精準定位「為什麼 fault」。

---

## 10. ★ 對照練習:追 Linux 的 `write()` 路徑

你剛做了 `svc → do_syscall → sys_write`。來看 Linux 同一條路徑,你會發現骨架一模一樣:

用 [Bootlin Elixir](https://elixir.bootlin.com/linux/latest/source) 依序追:
1. `arch/arm64/kernel/entry.S` 的 `el0_sync` / `el0_svc` —— **和你的 `el0_sync` 對應**,一樣讀 ESR 判斷是不是 SVC。
2. `el0_svc` → `invoke_syscall` → `sys_call_table[nr]` —— **就是你的 `syscall_table[nr]`**。
3. `SYSCALL_DEFINE3(write, ...)`(在 `fs/read_write.c`)—— **就是你的 `sys_write`**,只是後面接 VFS(模組 8 你會做 VFS)。

**對照作業(必做)**:把你核心的 syscall 路徑,和 Linux 這三層並排畫成一張圖,標出對應關係。做完你會很有底氣地說「我知道 `write()` 在 Linux 裡發生什麼事」。

---

## 11. 通用接口設計與對映 Linux

| 你的設計 | Linux 對應 |
|---|---|
| `syscall_table[]` | **同名概念** `sys_call_table` |
| `do_syscall` | `invoke_syscall` / `el0_svc_common` |
| `sys_write` | `SYSCALL_DEFINE3(write,...)` |
| MMU 頁表 / TTBR0/1 | `arch/arm64/mm/`、`swapper_pg_dir` |
| EL0/EL1 切換 | `kernel_entry`/`kernel_exit` + `eret` |

---

## 12. 作業

### 作業 7-1(必做):MMU 跑起來
啟用恆等映射 MMU,核心照常運作、UART 仍可用(週邊標 device)。
**驗收**:開 MMU 前後行為一致(UART 能印字、計時器照常 tick);能解釋為何週邊要 device 屬性,以及為什麼 `0x40000000` 也要映射。

### 作業 7-2(必做):syscall 全通
不看第 7 節的答案,自己寫出 `el0_sync` 從 trap frame 取 x0、x1、x2、x8 的偏移,EL0 程式透過 `write`/`exit` syscall 動作。
**驗收**:第 8 節里程碑輸出正確。

### 作業 7-3(必做):對照 Linux write 路徑
完成第 10 節對照圖。
**驗收**:圖上三層對應清楚。

### 作業 7-4(挑戰):第二個 syscall
加一個 `sys_getpid`(回傳 `current->pid`),讓 EL0 程式印出自己的 pid。
**驗收**:EL0 程式印出正確 pid。

### 作業 7-5(挑戰):獨立位址空間
給使用者程式一份獨立頁表(自己的 TTBR0),把它的程式與堆疊映射到低位址 VA,並限制 EL0 無法存取核心頁。驗證「EL0 碰核心記憶體會 fault」。
**驗收**:兩個使用者程式用相同 VA 卻互不干擾;越權存取被擋。

---

## 13. 本模組檢查清單

- [ ] 說得出使用者/核心分離的兩道牆(特權 + 位址空間)
- [ ] 理解 MMU:VA→PA 翻譯、頁表、TTBR0/1
- [ ] 親手啟用 MMU,核心不當機、MMIO 仍可用
- [ ] 理解並實作 syscall(svc → 分派 → eret)
- [ ] EL0 程式透過 syscall 印字成功
- [ ] 完成對照 Linux `write()` 路徑
- [ ] 看過 Linux 的 `el0_svc` 與 `sys_call_table`

做完以上,前往 **[模組 8 — 驅動框架 + VFS + FAT](./08-drivers-vfs-fat.md)**。我們會建立通用的裝置驅動模型與 VFS 抽象,讀寫 SD 卡,掛上 FAT32 檔案系統,從卡上讀出一個真實檔案 —— 這是本課抽象設計的高潮。
