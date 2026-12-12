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

---

## 5. 動手做(一):啟用 MMU(核心恆等映射)

第一步只求「MMU 開著、核心照常跑」。做法:建一個**恆等映射(identity map)** 的頁表(VA == PA),讓開 MMU 前後行為一致,再逐步加使用者映射。

`kernel/mmu.c`(概念骨架,用 2MB block 簡化):
```c
#include "types.h"
#include "memory.h"

/* 記憶體屬性:一般 RAM(可快取)vs 裝置(不可快取,給 MMIO) */
#define MAIR_DEVICE_nGnRnE 0x00
#define MAIR_NORMAL        0xFF
#define MAIR_VALUE (MAIR_DEVICE_nGnRnE << 0) | (MAIR_NORMAL << 8)

/* L2 block descriptor 旗標(2MB 大頁) */
#define PT_BLOCK   0x1
#define PT_AF      (1 << 10)   /* access flag,不設會 fault */
#define PT_NORMAL  (1 << 2)    /* 指向 MAIR index 1 = normal */
#define PT_DEVICE  (0 << 2)    /* MAIR index 0 = device */

static uint64_t l1_table[512] __attribute__((aligned(4096)));
static uint64_t l2_table[512] __attribute__((aligned(4096)));

void mmu_init(void)
{
        /* L1[0] 指向 L2 表(涵蓋 0 ~ 1GB) */
        l1_table[0] = (uint64_t)l2_table | 0x3;   /* table descriptor */

        /* L2:每個 entry 映射 2MB。恆等映射 0~1GB */
        for (int i = 0; i < 512; i++) {
                uint64_t pa = (uint64_t)i << 21;   /* i * 2MB */
                uint64_t attr = PT_BLOCK | PT_AF;
                /* 週邊區(>= 0x3F000000)標成 device,其餘 normal */
                attr |= (pa >= PBASE) ? PT_DEVICE : PT_NORMAL;
                l2_table[i] = pa | attr;
        }

        /* 設定 MAIR、TCR、TTBR0,然後開 MMU(SCTLR.M=1) */
        uint64_t mair = MAIR_VALUE;
        asm volatile("msr mair_el1, %0" :: "r"(mair));

        /* TCR:4KB 粒度、48-bit VA 等(數值細節見 ARM 手冊) */
        uint64_t tcr = (16UL << 0)   /* T0SZ: 64-48=16 */
                     | (0UL << 14)   /* 4KB granule */
                     | (3UL << 12);  /* inner shareable 等(簡化) */
        asm volatile("msr tcr_el1, %0" :: "r"(tcr));
        asm volatile("msr ttbr0_el1, %0" :: "r"((uint64_t)l1_table));

        asm volatile("dsb ish; isb");
        uint64_t sctlr;
        asm volatile("mrs %0, sctlr_el1" : "=r"(sctlr));
        sctlr |= 1;                  /* M bit:啟用 MMU */
        asm volatile("msr sctlr_el1, %0" :: "r"(sctlr));
        asm volatile("isb");
}
```

> **這段刻意簡化**(2MB block、單一恆等映射)。目的是「讓學生親手把 MMU 開起來、核心不當機」,建立信心。完整的 4 層頁表、per-process 位址空間是進階作業。MMU 的每個暫存器(TCR/MAIR/SCTLR)都對應 ARM 手冊一段,鼓勵學生查手冊對照,培養讀規格的能力。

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

### 向量表已備好入口
模組 4 的 `vectors.S` 已經把 `Lower EL AArch64 Synchronous`(+0x400)導向 `el0_sync → sync_handler`。現在讓 `sync_handler` 真正處理 SVC。

`kernel/syscall.c`:
```c
#include "types.h"
#include "kprintf.h"
#include "char_device.h"

/* 系統呼叫表:對映 Linux 的 sys_call_table */
typedef long (*syscall_fn)(long, long, long);

static long sys_write(long fd, long buf, long len)
{
        (void)fd;
        const char *s = (const char *)buf;
        for (long i = 0; i < len; i++)
                console->putc(console, s[i]);
        return len;
}

static long sys_exit(long code, long a1, long a2)
{
        (void)a1; (void)a2;
        kprintf("user exited with code %ld\n", code);
        extern void schedule(void);
        schedule();
        return 0;
}

#define NR_SYSCALLS 8
static syscall_fn syscall_table[NR_SYSCALLS] = {
        [1] = sys_write,
        [2] = sys_exit,
};

/* 由組語 el0_sync 呼叫,傳入 trap frame(x0~x7 是參數,x8 是號碼) */
long do_syscall(long x0, long x1, long x2, long nr)
{
        if (nr <= 0 || nr >= NR_SYSCALLS || !syscall_table[nr]) {
                kprintf("bad syscall %ld\n", nr);
                return -1;
        }
        return syscall_table[nr](x0, x1, x2);
}
```

`vectors.S` 的 `el0_sync` 改為(讀 ESR 確認 SVC,把參數與號碼傳給 C):
```asm
el0_sync:
        kernel_entry
        mrs     x25, esr_el1          // 例外原因暫存器
        lsr     x24, x25, #26         // EC 欄位(bit 26-31)
        cmp     x24, #0x15            // 0x15 = SVC from AArch64
        b.ne    1f
        // 是 syscall:x0~x2 參數(已存在 trap frame),x8 號碼
        ldr     x0, [sp, #16 * 0]     // x0
        ldr     x1, [sp, #0]          // (示意:實際依 trap frame 佈局取 x1,x2,x8)
        // ... 取出 x2、x8 ...
        bl      do_syscall
        str     x0, [sp, #16 * 0]     // 回傳值寫回 trap frame 的 x0
1:      kernel_exit
```

> **注意**:上面組語為教學示意,實際要依你 `kernel_entry` 的 trap frame 佈局精確取出 x1、x2、x8。作業會請你把它接正確。重點理解:**syscall = 一種「特意觸發的同步例外」,參數靠約定好的暫存器傳遞**。

### 動手做(三):降到 EL0 執行一段使用者程式

把一段程式碼「發射」到 EL0:設好 EL0 的堆疊、要跳的位址(`ELR_EL1`)、目標狀態(`SPSR_EL1` 設為 EL0),然後 `eret`。

```c
/* 一段「使用者程式」:只能透過 syscall 做事 */
static void user_program(void)
{
        const char *msg = "hello from EL0 via syscall!\n";
        long len = 28;
        /* 內嵌組語:x8=1(write),x0=fd,x1=buf,x2=len,svc #0 */
        asm volatile(
                "mov x8, #1\n"
                "mov x0, #1\n"
                "mov x1, %0\n"
                "mov x2, %1\n"
                "svc #0\n"
                :: "r"(msg), "r"(len) : "x0","x1","x2","x8");
        asm volatile("mov x8, #2; mov x0, #0; svc #0");  /* exit */
}

void enter_el0(void (*fn)(void), void *user_stack)
{
        asm volatile(
                "msr elr_el1, %0\n"       /* 回去要跳的位址 */
                "msr sp_el0, %1\n"        /* EL0 的堆疊 */
                "mov x0, #0\n"            /* SPSR:EL0t、開中斷 */
                "msr spsr_el1, x0\n"
                "eret\n"                  /* 降到 EL0 執行 fn */
                :: "r"(fn), "r"(user_stack) : "x0");
}
```

在 `kmain` 配一頁當 user stack,呼叫 `enter_el0(user_program, stack_top)`。

---

## 8. 驗收里程碑

`make run` 後,一段跑在 **EL0** 的程式,透過 `svc` 系統呼叫請核心印出:
```
hello from EL0 via syscall!
user exited with code 0
```
**成功條件**:訊息是「使用者程式無法直接碰 UART,而是經 syscall 由核心印出」。你可以驗證保護生效:讓 `user_program` 試著直接 `mmio_write` UART → 觸發例外被擋(因 EL0 無權碰,或該頁未映射給 EL0)。**這代表保護牆立起來了。**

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
**驗收**:開 MMU 前後行為一致;能解釋為何週邊要 device 屬性。

### 作業 7-2(必做):syscall 全通
把 `el0_sync` 的參數取值接正確,EL0 程式透過 `write`/`exit` syscall 動作。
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
