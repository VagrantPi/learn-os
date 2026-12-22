# 模組 4 — 例外、中斷與計時器(讓核心有心跳)

> **本模組地圖**:目前你的核心是「一條路走到底」。真正的 OS 必須能**被外界打斷**去處理事件(鍵盤來了、計時器到了)。這裡我們設定 **AArch64 例外向量表**、處理**計時器中斷**,讓核心第一次有規律的「心跳」。這是搶佔式多工(模組 5)的前提,也是全課第一個難度高峰。
>
> 上承:[模組 3 — 記憶體管理](./03-memory.md)。下接:[模組 5 — 多工與排程](./05-scheduling.md)。
>
> ★ **本模組含里程碑 X**:編譯並開機一個真的 Linux kernel,對照它的中斷/計時器。

---

## 1. 學習目標

做完這個模組,你會:

- 理解 AArch64 的**例外模型**:Exception Level(EL0~EL3)、四類例外(同步/IRQ/FIQ/SError)。
- 會寫 **例外向量表 `vectors.S`**,並用 `VBAR_EL1` 註冊它。
- 會寫**中斷進出的組語**:保存/還原現場(trap frame),再呼叫 C 處理函式。
- 設計通用介面 `struct irq_chip` 與 `request_irq()`,對映 Linux。
- 設定 **ARM Generic Timer**,讓它週期性觸發 IRQ,印出 tick。
- (里程碑 X)在真樹莓派/QEMU 上編譯開機真 Linux,看它的開機與中斷訊息。

---

## 2. 先備知識

- [模組 1](./01-boot-and-blink.md):`boot.S`、MMIO。
- [模組 2](./02-uart-kprintf.md):`kprintf`(印 tick 用)。
- [模組 3](./03-memory.md):`list.h`(中斷處理註冊表會用)。
- 心理準備:這模組同時碰組語、硬體手冊與 CPU 架構,是目前最硬的一關。**慢慢來,每一步都用 GDB 驗證。**

---

## 3. 為什麼需要中斷(動機:輪詢的痛)

模組 2 讀鍵盤是這樣:
```c
while (uart_rxfifo_empty())   /* CPU 原地空轉,什麼都不能做 */
        ;
```
這叫**輪詢(polling)**:CPU 綁死在等一件事上。若同時要等鍵盤、等計時器、等網路 —— 輪詢就崩潰了(一次只能等一個)。

**中斷(interrupt)** 反過來:CPU 該幹嘛幹嘛,硬體有事時**主動打斷** CPU,跳去處理,處理完再回到原本的地方繼續。這是 OS 能「同時應付很多事」的根本機制。而**計時器中斷**更是搶佔式多工的心臟:每隔固定時間打斷一次,OS 就能定期奪回控制權、切換 task。

---

## 4. 核心概念一:AArch64 例外模型

「例外(exception)」是 ARM 的統稱,包含:中斷、系統呼叫、非法指令、記憶體錯誤等 —— 任何「打斷正常執行流」的事件。

### Exception Level(特權等級)

```
 EL3  Secure Monitor(韌體,我們不碰)
 EL2  Hypervisor(虛擬化,模組 10 才碰)
 EL1  作業系統核心   ← 我們的核心跑在這裡
 EL0  使用者程式     ← 模組 7 的使用者程式跑這裡
```
數字越大權限越高。我們的核心在 **EL1**。

> ⚠️ **但開機時你不在 EL1!** 樹莓派真機的韌體交給核心時是 **EL2**;QEMU 用 `-kernel` 載入 ELF 時更是從 **EL3** 開始(實測 QEMU 11 `raspi3b`)。模組 1~3 沒用到例外,所以沒差;從這個模組起,`boot.S` 必須先**降到 EL1**,否則設定 `VBAR_EL1`、計時器全都不會生效(第 6.0 節)。使用者程式(模組 7)在 EL0,要做特權操作得透過「同步例外」(`svc` 指令)進到 EL1 —— 那就是系統呼叫。

### 四類例外

| 類型 | 意思 |
|---|---|
| **Synchronous(同步)** | 由當前指令直接造成:`svc`(系統呼叫)、非法指令、缺頁 |
| **IRQ** | 一般硬體中斷:計時器、UART、GPIO |
| **FIQ** | 快速中斷(較高優先權,用途較特殊) |
| **SError** | 系統錯誤(通常是嚴重硬體問題) |

### 例外向量表:16 個入口

當例外發生,CPU 會跳到 `VBAR_EL1`(我們設定的向量表基底)加上一個固定偏移。向量表有 **16 個入口**,每個 **128 bytes 對齊**,分成 4 組 × 4 類:

```
 VBAR_EL1 + 0x000   Current EL, SP_EL0 : Synchronous
          + 0x080   Current EL, SP_EL0 : IRQ
          + 0x100   Current EL, SP_EL0 : FIQ
          + 0x180   Current EL, SP_EL0 : SError
          + 0x200   Current EL, SP_ELx : Synchronous   ← 核心自己出錯走這組
          + 0x280   Current EL, SP_ELx : IRQ           ← ★ 計時器中斷走這裡
          + 0x300   Current EL, SP_ELx : FIQ
          + 0x380   Current EL, SP_ELx : SError
          + 0x400   Lower EL, AArch64  : Synchronous   ← ★ 使用者 syscall 走這裡(模組 7)
          + 0x480   Lower EL, AArch64  : IRQ
          ...(+0x580 SError)
          + 0x600   Lower EL, AArch32  : ...(我們用不到 32-bit)
```

- 我們的核心用 `SP_EL1`(SP_ELx 那組),所以**核心執行中發生的 IRQ 走 `+0x280`**。
- 模組 7 使用者程式(EL0=Lower EL)的 `svc` 走 `+0x400`。

---

## 5. 核心概念二:中斷來了要「保存現場」

被中斷時,CPU 正在跑某段程式,一堆暫存器裡有它的資料。我們的處理函式也要用暫存器 —— 若不先**把被中斷者的暫存器存起來(保存現場)**,處理完就回不到原狀了。

所以每個向量入口做的事是:
```
保存所有通用暫存器 x0~x30 到堆疊(這塊叫 trap frame / 現場)
   → 呼叫 C 寫的處理函式
   → 從堆疊還原 x0~x30
   → eret(exception return,回到被中斷的地方)
```
這段「存/還原」必須用組語寫(C 沒辦法精準控制每個暫存器),但它很機械,寫一個巨集重複套用即可。

---

## 6. 動手做(一):例外向量表 `vectors.S`

### 6.0 先降到 EL1(修改 `boot.S`)

把模組 1 `boot.S` 的 `core0:` 段開頭改成下面這樣(`hang` 之前的部分不變,清 `.bss` 與 `bl kmain` 接在 `el1_entry` 後面):

```asm
core0:
        // ── 步驟 1.5:降到 EL1(模組 4 加入)──
        // QEMU raspi3b 從 EL3 開機,真機韌體則交給我們 EL2;核心要跑在 EL1。
        // 不管從哪一層進來,都先把 EL1 的環境設好,再用 eret「假裝從例外返回」降下去。
        mrs     x0, CurrentEL
        lsr     x0, x0, #2             // CurrentEL 的 bit[3:2] 才是 EL 編號
        cmp     x0, #1
        b.eq    el1_entry              // 已經在 EL1(少見),直接往下

        mov     x1, #(1 << 31)         // HCR_EL2.RW=1:EL1 用 AArch64
        msr     hcr_el2, x1
        mov     x1, #3                 // CNTHCTL_EL2:允許 EL1 存取實體計時器
        msr     cnthctl_el2, x1
        msr     cntvoff_el2, xzr       // 虛擬計時器偏移 = 0
        ldr     x1, =0x30d00800        // SCTLR_EL1:保留位設 1,MMU/快取先關
        msr     sctlr_el1, x1

        mov     x1, #0x3c5             // SPSR:目標 = EL1h(用 SP_EL1),DAIF 全遮罩
        adr     x2, el1_entry          // 返回位址 = 下面的 el1_entry
        cmp     x0, #3
        b.ne    from_el2
        ldr     x3, =0x431             // SCR_EL3:NS=1(非安全)、RW=1(下層 AArch64)、bit4/5 保留位
        msr     scr_el3, x3
        msr     spsr_el3, x1
        msr     elr_el3, x2
        eret                           // EL3 → EL1
from_el2:
        msr     spsr_el2, x1
        msr     elr_el2, x2
        eret                           // EL2 → EL1

el1_entry:
        // ── 步驟 2:設定堆疊指標 ──
        // 注意:每個 EL 有自己的 sp,所以一定要在「降到 EL1 之後」才設。
        // 堆疊往低位址成長,把 sp 設在 _start(0x80000)之下,
        // 這樣堆疊使用 0x80000 以下的空間,不會踩到程式碼。
        ldr     x0, =_start
        mov     sp, x0

        /* 註冊例外向量表基底 */
        ldr     x0, =vectors
        msr     vbar_el1, x0
        // ……接著是原本的「步驟 3:清零 .bss」與「步驟 4:bl kmain」
```

**逐點說明**:
- **降級只有一個方法:`eret`**。CPU 不能「直接切到」較低的 EL,只能假裝「從例外返回」:把目標狀態寫進 `SPSR_ELx`、目標位址寫進 `ELR_ELx`,執行 `eret` 就落到那裡。
- `SPSR = 0x3c5`:低 4 bit `0101` = **EL1h**(EL1 + 使用 `SP_EL1`);`0x3c0` = D、A、I、F 四個例外遮罩全開(先別讓中斷進來,等 `kmain` 準備好再 `local_irq_enable()`)。
- `HCR_EL2.RW = 1`:告訴 CPU「EL1 是 64-bit」,不設會變成 32-bit 而當機。
- `CNTHCTL_EL2 = 3`:允許 EL1 讀計數器、用計時器,不設的話 EL1 一碰計時器就陷入 EL2。
- `SCR_EL3 = 0x431`(只有從 EL3 進來時):`NS=1` 讓下層是「非安全世界」、`RW=1` 讓下層是 64-bit。
- **sp 要在 `eret` 之後才設**:每個 EL 有自己的堆疊指標,在 EL3 設的 sp,到 EL1 就看不到了。
- 對照 Linux:`arch/arm64/kernel/head.S` 的 `init_kernel_el` 做的是同一件事(它還會視情況留在 EL2 用 VHE)。

> 用 `kprintf` 驗證:`asm volatile("mrs %0, CurrentEL" : "=r"(el)); kprintf("EL%lu\n", el >> 2);` 應印出 `EL1`。

### 6.1 向量表本體

`arch/aarch64/vectors.S`:
```asm
/* 保存 x0~x30 + ELR_EL1 + SPSR_EL1 到堆疊(往下開 272 bytes,保持 16-byte 對齊)。
 * ELR/SPSR 一定要存:模組 5 會在中斷裡切換 task,別的 task 的中斷會覆蓋掉這兩個暫存器,
 * 被搶佔的 task 回來時若直接 eret,會跳到「別人」的 PC。 */
.macro kernel_entry
        sub     sp, sp, #272
        stp     x0,  x1,  [sp, #16 * 0]
        stp     x2,  x3,  [sp, #16 * 1]
        stp     x4,  x5,  [sp, #16 * 2]
        stp     x6,  x7,  [sp, #16 * 3]
        stp     x8,  x9,  [sp, #16 * 4]
        stp     x10, x11, [sp, #16 * 5]
        stp     x12, x13, [sp, #16 * 6]
        stp     x14, x15, [sp, #16 * 7]
        stp     x16, x17, [sp, #16 * 8]
        stp     x18, x19, [sp, #16 * 9]
        stp     x20, x21, [sp, #16 * 10]
        stp     x22, x23, [sp, #16 * 11]
        stp     x24, x25, [sp, #16 * 12]
        stp     x26, x27, [sp, #16 * 13]
        stp     x28, x29, [sp, #16 * 14]
        mrs     x21, elr_el1            /* 被打斷的指令位址 */
        mrs     x22, spsr_el1           /* 被打斷時的處理器狀態(含 DAIF) */
        stp     x30, x21, [sp, #16 * 15]
        str     x22,      [sp, #16 * 16]
.endm

.macro kernel_exit
        ldr     x22,      [sp, #16 * 16]
        ldp     x30, x21, [sp, #16 * 15]
        msr     elr_el1, x21            /* 先還原 ELR/SPSR(x21、x22 下面會再被正確還原) */
        msr     spsr_el1, x22
        ldp     x0,  x1,  [sp, #16 * 0]
        ldp     x2,  x3,  [sp, #16 * 1]
        ldp     x4,  x5,  [sp, #16 * 2]
        ldp     x6,  x7,  [sp, #16 * 3]
        ldp     x8,  x9,  [sp, #16 * 4]
        ldp     x10, x11, [sp, #16 * 5]
        ldp     x12, x13, [sp, #16 * 6]
        ldp     x14, x15, [sp, #16 * 7]
        ldp     x16, x17, [sp, #16 * 8]
        ldp     x18, x19, [sp, #16 * 9]
        ldp     x20, x21, [sp, #16 * 10]
        ldp     x22, x23, [sp, #16 * 11]
        ldp     x24, x25, [sp, #16 * 12]
        ldp     x26, x27, [sp, #16 * 13]
        ldp     x28, x29, [sp, #16 * 14]
        add     sp, sp, #272
        eret                          /* 回到被中斷處 */
.endm

/* 每個向量入口必須 128-byte 對齊,用 .align 7 (2^7=128) */
.macro ventry label
        .align 7
        b       \label
.endm

.align 11                             /* 向量表基底要 2KB(2^11)對齊 */
.global vectors
vectors:
        /* Current EL, SP_EL0 */
        ventry  unhandled          /* Synchronous */
        ventry  unhandled          /* IRQ */
        ventry  unhandled          /* FIQ */
        ventry  unhandled          /* SError */
        /* Current EL, SP_ELx  ← 核心執行中 */
        ventry  unhandled          /* Synchronous */
        ventry  el1_irq            /* ★ IRQ:計時器走這裡 */
        ventry  unhandled          /* FIQ */
        ventry  unhandled          /* SError */
        /* Lower EL, AArch64  ← 使用者程式(模組 7 用) */
        ventry  el0_sync           /* Synchronous:syscall(模組 7 實作) */
        ventry  el0_irq            /* IRQ */
        ventry  unhandled          /* FIQ */
        ventry  unhandled          /* SError */
        /* Lower EL, AArch32(用不到) */
        ventry  unhandled
        ventry  unhandled
        ventry  unhandled
        ventry  unhandled

el1_irq:
        kernel_entry
        bl      irq_handler         /* 呼叫 C 的中斷處理 */
        kernel_exit

el0_irq:
        kernel_entry
        bl      irq_handler
        kernel_exit

/* 模組 7 才實作真正內容,先導向未處理 */
el0_sync:
        kernel_entry
        bl      sync_handler
        kernel_exit

unhandled:
        kernel_entry
        bl      unhandled_exception   /* 印錯誤後停住 */
        kernel_exit
```

在 `boot.S` 的 `el1_entry:`(設好堆疊之後、`bl kmain` 之前)加入註冊向量表(6.0 節的程式碼已經包含):
```asm
        /* 註冊例外向量表基底 */
        ldr     x0, =vectors
        msr     vbar_el1, x0
```

---

## 7. 動手做(二):中斷控制器介面 `irq_chip`

`include/irq.h`:
```c
#ifndef _IRQ_H
#define _IRQ_H
#include "types.h"

/* 中斷控制器抽象:對映 Linux 的 struct irq_chip */
struct irq_chip {
        void (*enable)(unsigned int irq);
        void (*disable)(unsigned int irq);
        void (*ack)(unsigned int irq);
};

typedef void (*irq_handler_t)(unsigned int irq, void *data);

void irq_init(struct irq_chip *chip);
int  request_irq(unsigned int irq, irq_handler_t handler, void *data);
void irq_handler(void);            /* 由 vectors.S 呼叫 */

/* 開/關 CPU 對 IRQ 的總回應(操作 DAIF) */
static inline void local_irq_enable(void)  { asm volatile("msr daifclr, #2" ::: "memory"); }
static inline void local_irq_disable(void) { asm volatile("msr daifset, #2" ::: "memory"); }

/* 存下目前的 DAIF 再關中斷;之後用 restore 恢復「原本的狀態」(原本關著就維持關著)。
 * 在可能從中斷處理裡被呼叫的函式(如 schedule)要用這一對,不能無條件 enable。 */
static inline uint64_t local_irq_save(void)
{
        uint64_t flags;
        asm volatile("mrs %0, daif\n\tmsr daifset, #2" : "=r"(flags) :: "memory");
        return flags;
}
static inline void local_irq_restore(uint64_t flags) { asm volatile("msr daif, %0" :: "r"(flags) : "memory"); }

#endif
```

`kernel/irq.c`:
```c
#include "irq.h"
#include "kprintf.h"

#define NR_IRQS 64
static struct irq_chip *the_chip;
static irq_handler_t handlers[NR_IRQS];
static void *handler_data[NR_IRQS];

void irq_init(struct irq_chip *chip)
{
        the_chip = chip;
}

int request_irq(unsigned int irq, irq_handler_t handler, void *data)
{
        if (irq >= NR_IRQS)
                return -1;
        handlers[irq] = handler;
        handler_data[irq] = data;
        if (the_chip && the_chip->enable)
                the_chip->enable(irq);
        return 0;
}

/* 由 vectors.S 的 el1_irq 呼叫。
 * 真實系統會問中斷控制器「是哪個 IRQ」;這裡計時器驅動會直接判斷,
 * 我們示範用一個 pending 查詢(見下方 timer/bcm 驅動)。 */
void irq_handler(void)
{
        extern unsigned int bcm_pending_irq(void);
        unsigned int irq = bcm_pending_irq();
        if (irq < NR_IRQS && handlers[irq]) {
                if (the_chip && the_chip->ack)
                        the_chip->ack(irq);
                handlers[irq](irq, handler_data[irq]);
        } else {
                kprintf("spurious irq %u\n", irq);
        }
}

void unhandled_exception(void)
{
        uint64_t esr, elr, far;
        asm volatile("mrs %0, esr_el1" : "=r"(esr));   /* 例外原因(Exception Syndrome) */
        asm volatile("mrs %0, elr_el1" : "=r"(elr));   /* 出事的指令位址 */
        asm volatile("mrs %0, far_el1" : "=r"(far));   /* 若是記憶體錯誤:出事的資料位址 */
        kprintf("!!! unhandled exception: ESR=0x%lx (EC=0x%lx) ELR=0x%lx FAR=0x%lx\n",
                esr, esr >> 26, elr, far);
        kprintf("    halting.\n");
        while (1)
                ;
}

void sync_handler(void)              /* 模組 7 才真正實作 */
{
        kprintf("sync exception (syscall placeholder)\n");
}
```

---

## 8. 動手做(三):ARM Generic Timer

樹莓派每個核心都有一個 **ARM Generic Timer**。我們讓它每隔固定時間觸發 IRQ。它的路由要透過 BCM2836/2837 的「local peripherals」(基底 `0x40000000`)。

> **為什麼用 CNTV(虛擬計時器)而不是 CNTP(實體計時器)?** Generic Timer 有好幾個計時器,EL1 最常用的是這兩個(Linux 的 `arch_timer` 驅動會依開機時的 EL 自動挑一個,第 12 節的實測 log 就顯示它選了 phys)。實測在我們這套開機流程下(QEMU 11 `raspi3b`,ELF 從 EL3 降到 EL1),**CNTP 設好後 `ISTATUS` 永遠不會亮、也不會發中斷,CNTV 則完全正常**,所以本教材用 CNTV。兩者用法一模一樣,只是暫存器名稱 `cntp_*` ↔ `cntv_*`、路由位元 bit1 ↔ bit3 不同。

`drivers/timer_arm.c`:
```c
#include "types.h"
#include "mmio.h"
#include "irq.h"
#include "kprintf.h"

/* BCM local peripherals(per-core 中斷路由) */
#define LOCAL_BASE          0x40000000UL
#define CORE0_TIMER_IRQCNTL (LOCAL_BASE + 0x40)   /* 開啟哪個 timer 中斷路由到 core0 */
#define CORE0_IRQ_SOURCE    (LOCAL_BASE + 0x60)   /* 讀:core0 目前的中斷來源 */

#define TIMER_IRQ 3                                /* 我們給 CNTV 中斷一個邏輯編號(= 路由 bit 位置) */

static uint64_t interval;                          /* 每次中斷間隔(timer tick 數) */
static volatile uint64_t jiffies;                  /* 開機至今的 tick 計數 */

/* 讀寫 ARM generic timer 系統暫存器。
 * 用「虛擬計時器」CNTV(cntv_*)。
 * (實測 QEMU 11 raspi3b 的實體計時器 CNTP 不會觸發,CNTV 正常。) */
static inline uint64_t read_cntfrq(void) { uint64_t v; asm volatile("mrs %0, cntfrq_el0" : "=r"(v)); return v; }
static inline void write_tval(uint64_t v) { asm volatile("msr cntv_tval_el0, %0" :: "r"(v)); }
static inline void enable_cnt(void)       { asm volatile("msr cntv_ctl_el0, %0" :: "r"(1UL)); }

static void timer_isr(unsigned int irq, void *data)
{
        (void)irq; (void)data;
        jiffies++;
        write_tval(interval);              /* 重新裝載,下一次中斷 */
        if (jiffies % 100 == 0)            /* 每 100 tick 印一次,避免洗版 */
                kprintf("tick! jiffies=%lu\n", jiffies);
}

/* 中斷控制器介面實作(這裡很精簡:enable 就是打開路由) */
static void bcm_enable(unsigned int irq)  { (void)irq; mmio_write(CORE0_TIMER_IRQCNTL, 1 << 3); } /* bit3 = nCNTVIRQ */
static void bcm_disable(unsigned int irq) { (void)irq; mmio_write(CORE0_TIMER_IRQCNTL, 0); }
static void bcm_ack(unsigned int irq)     { (void)irq; /* generic timer 靠重載 tval 清除 */ }
static struct irq_chip bcm_chip = { bcm_enable, bcm_disable, bcm_ack };

/* 給 irq_handler 查「現在是哪個 IRQ」 */
unsigned int bcm_pending_irq(void)
{
        uint32_t src = mmio_read(CORE0_IRQ_SOURCE);
        if (src & (1 << 3))                /* bit3 = CNTV(virtual timer) */
                return TIMER_IRQ;
        return 0xFFFFFFFF;
}

void timer_init(unsigned int hz)
{
        irq_init(&bcm_chip);
        uint64_t freq = read_cntfrq();     /* timer 頻率(Hz) */
        interval = freq / hz;              /* 想要每秒 hz 次中斷 */
        kprintf("timer: cntfrq=%lu, interval=%lu (%u Hz)\n", freq, interval, hz);
        request_irq(TIMER_IRQ, timer_isr, NULL);
        write_tval(interval);
        enable_cnt();
}

uint64_t timer_jiffies(void) { return jiffies; }
```

---

## 9. 動手做(四):串起來

`kernel/kmain.c`:
```c
#include "types.h"
#include "char_device.h"
#include "kprintf.h"
#include "memory.h"
#include "irq.h"

struct char_device *uart_pl011_init(void);
void timer_init(unsigned int hz);

void kmain(void)
{
        struct char_device *uart = uart_pl011_init();
        console_set(uart);
        mem_init();
        kprintf("myos: interrupt module\n");

        timer_init(100);            /* 每秒 100 次中斷 */
        /* 想驗證向量表?在這裡放一行 asm volatile("brk #0x42");
         * 應印出 unhandled exception: ESR=0xf2000042 (EC=0x3c) 與 brk 所在位址 */
        local_irq_enable();         /* 打開 CPU 對 IRQ 的總開關 */

        kprintf("waiting for timer ticks...\n");
        while (1)
                asm volatile("wfi"); /* Wait For Interrupt:沒事就省電睡,有中斷才醒 */
}
```

更新 Makefile 來源檔,加入 `arch/aarch64/vectors.S`、`kernel/irq.c`、`drivers/timer_arm.c`。

同時加一個「精準計時」模式給自動測試用(原因見第 11 節):
```makefile
SRCS_S  := arch/aarch64/boot.S arch/aarch64/vectors.S
ICOUNT  := -icount shift=auto,sleep=off

run-icount: kernel8.elf
	$(QEMU) $(ICOUNT) -kernel $<

test: kernel8.elf
	QEMU_EXTRA='$(ICOUNT)' TIMEOUT=5 ../tools/qemu-test.sh $< \
		'myos: interrupt module' 'interval=625000 \(100 Hz\)' \
		'tick! jiffies=100' 'tick! jiffies=200' 'tick! jiffies=300'
```

---

## 10. 驗收里程碑

`make run` 後,核心進入 `wfi` 睡眠,但計時器每秒打斷它 100 次,你會看到規律的:
```
timer: cntfrq=62500000, interval=625000 (100 Hz)
waiting for timer ticks...
tick! jiffies=100
tick! jiffies=200
tick! jiffies=300
...
```
**成功條件:tick 規律遞增。** 這代表:向量表正確、中斷能進入 C、計時器正確重載。**你的核心有了心跳** —— 這是搶佔式多工的前提。

---

## 11. 常見坑與除錯

| 症狀 | 原因 | 解法 |
|---|---|---|
| 一開中斷就當機/重開 | 向量表沒對齊(每入口 128B、基底 2KB) | 檢查 `.align 7` 與 `.align 11` |
| 進中斷後回來就亂掉 | 保存/還原現場不對稱 | `kernel_entry`/`kernel_exit` 存還的暫存器要完全對應 |
| 完全沒有 tick | 還在 EL3/EL2(沒降到 EL1);或忘了 `local_irq_enable()`;或路由沒開 | 印 `CurrentEL`(第 6.0 節);檢查 DAIF、`CORE0_TIMER_IRQCNTL` |
| 計時器到期了 `ISTATUS` 卻不亮、沒中斷 | 用了 CNTP(實體計時器) | 改用 CNTV(`cntv_*`、路由 bit3),見第 8 節 |
| tick 有在跑,但比預期**慢很多**(macOS 上 100Hz 約只剩 12Hz) | QEMU 在主機上喚醒計時器有延遲(實測約 80ms),不是你的 bug | `make run-icount`(`-icount shift=auto,sleep=off`):tick 間隔精準,但虛擬時間會跑得比真實時間快;真機無此問題 |
| 只 tick 一次就停 | ISR 沒重載 `tval` | 確認 `write_tval(interval)` |
| tick 頻率不對 | `cntfrq` 讀錯或 `hz` 算錯 | 印出 `cntfrq` 對照 |
| `spurious irq` 洗版 | pending 判斷錯,或 ack 沒清 | 檢查 `bcm_pending_irq` 的 bit |
| 一開機就印 `unhandled exception` | 向量表有進來(好消息),但某條指令出錯 | 看印出的 `EC`(例外類別)與 `ELR`(出事指令位址),用 `llvm-objdump -d kernel8.elf` 對照 |

> **除錯核心技巧**:在 `el1_irq` 一進去就 `bl` 一個「印 X」的函式,確認中斷至少有進來。中斷相關 bug 幾乎都靠「二分定位:到底進到哪一步」來抓。GDB 在 `irq_handler` 下中斷點單步,看 trap frame 的暫存器值。

---

## 12. ★ 里程碑 X:開機一個真的 Linux,對照你的心跳

現在你自己做了「計時器中斷 → tick」。來看看真 Linux 做同一件事:

```bash
# 方式 A(最快):用 QEMU 直接開機樹莓派官方預建的 Linux kernel + device tree
mkdir linux-rpi && cd linux-rpi
curl -LO https://github.com/raspberrypi/firmware/raw/stable/boot/kernel8.img
curl -LO https://github.com/raspberrypi/firmware/raw/stable/boot/bcm2710-rpi-3-b.dtb
qemu-system-aarch64 -M raspi3b -display none -serial stdio \
    -kernel kernel8.img -dtb bcm2710-rpi-3-b.dtb \
    -append "console=ttyAMA0,115200 earlycon=pl011,0x3f201000"
# 沒給根檔案系統,約 2 秒後會停在 "Kernel panic ... Unable to mount root fs" —— 這是預期的,
# 我們只要看前面的開機訊息。Ctrl-C 結束。

# 方式 B(真機):把 Raspberry Pi OS 燒進 SD 卡,接 USB-TTL 序列線看開機 log
```

實測(QEMU 11)擷取到的關鍵幾行:
```
[    0.000000] Booting Linux on physical CPU 0x0000000000 [0x410fd034]
[    0.000000] Machine model: Raspberry Pi 3 Model B
[    0.000000] arch_timer: cp15 timer running at 62.50MHz (phys).
[    0.004732] Calibrating delay loop (skipped), value calculated using timer frequency.. 125.00 BogoMIPS (lpj=250000)
[    0.050350] smp: Brought up 1 node, 4 CPUs
[    0.051300] CPU: All CPU(s) started at EL2
[    0.106202] clocksource: jiffies: mask: 0xffffffff max_cycles: 0xffffffff, max_idle_ns: 7645041785100000 ns
```
- `62.50MHz` 和你印出的 `cntfrq=62500000` 一樣 —— 同一顆計時器。
- `started at EL2`:QEMU 開機 Linux 映像時會先跑一段小開機碼把它放在 EL2;開機 ELF(我們的核心)則直接從 EL3 開始。這就是第 6.0 節要處理兩種情況的原因。
- `smp: Brought up ... 4 CPUs`:Linux 叫醒了另外 3 顆核心,我們目前讓它們 `wfe` 睡著(模組 10 的 SMP)。

觀察它的開機訊息,找這幾行(概念對照):
- `Booting Linux on physical CPU 0x0` ← 相當於你的 `core0`
- `arch_timer: ... Architected ... timer` ← **就是你剛設定的 ARM Generic Timer**
- `Calibrating delay loop` / jiffies 相關 ← 相當於你的 `jiffies`

**去看看原始碼**:Bootlin Elixir 搜:
- `arch/arm64/kernel/entry.S` —— Linux 的例外向量表,你會看到和你 `vectors.S` **一模一樣的 16 入口結構**、`kernel_entry`/`kernel_exit` 巨集(連名字都一樣!)。
- `drivers/clocksource/arm_arch_timer.c` —— Linux 怎麼驅動同一顆 ARM Generic Timer。
- `request_irq`(`kernel/irq/manage.c`)—— 你的 `request_irq` 的完整版。

**這一刻的領悟**:你不是在做玩具。你做的是 Linux 同一套機制的最小真實版,函式名都對得上。這正是這門課「看得懂 Linux」的兌現點。

---

## 13. 通用接口設計與對映 Linux

| 你的設計 | Linux 對應 |
|---|---|
| `vectors.S` 16 入口 | `arch/arm64/kernel/entry.S` |
| `struct irq_chip` | **同名** `struct irq_chip` |
| `request_irq(irq, handler, data)` | **同名** `request_irq()` |
| `local_irq_enable/disable` | **同名**(操作 DAIF/PSTATE) |
| `jiffies` | **同名**(Linux 的全域 tick 計數) |
| `wfi` 省電等待 | Linux idle loop 的 `cpu_do_idle` |

---

## 14. 作業

### 作業 4-1(必做):完成中斷 + 計時器
通過第 10 節里程碑,tick 規律遞增。
**驗收**:里程碑全綠;能用 GDB 在 `irq_handler` 停下並看 trap frame。

### 作業 4-2(必做):秒錶
用 `jiffies` 做一個「每過一秒印一次 `uptime = N sec`」的功能(100 Hz → 每 100 tick = 1 秒)。
**驗收**:每秒印一行、秒數正確。

### 作業 4-3(必做):UART 中斷化
讓 UART 的「收到字元」改用中斷(打開 `UART0_IMSC` 的 RX 中斷,在 `bcm_pending_irq`/handler 加上 UART 分支),收到字元時在 ISR 裡印出。這樣就不必輪詢等鍵盤。

提示(參考解已在 QEMU 驗證可行):
- PL011 的中斷不是直接接到 core0,而是先進**舊式 GPU 中斷控制器**(基底 `PBASE + 0xB200`),編號 **57**。
- 開啟:`UART0_IMSC` 設 bit4(RXIM)與 bit6(RTIM,收 FIFO 逾時;真機開了 FIFO 時,只有 RXIM 要等 FIFO 半滿才會觸發);再在 `PBASE + 0xB214`(ENABLE_IRQS_2)設 bit `57 - 32 = 25`。
- 判斷來源:`CORE0_IRQ_SOURCE` 的 **bit8** 表示「來自 GPU 中斷控制器」,再讀 `PBASE + 0xB208`(IRQ pending 2)的 bit25 確認是 UART。
- ISR 裡把 RX FIFO 讀到空(`FR` 的 RXFE),最後寫 `UART0_ICR` 清除中斷。
**驗收**:打字時透過中斷即時印出,主迴圈維持在 `wfi`。

### 作業 4-4(里程碑 X,必做):對照真 Linux
用方式 A 或 B 開機真 Linux,擷取開機 log,標出「arch timer」「CPU 0 booting」對應你核心的哪部分,寫 300 字對照心得。
**驗收**:能指出至少三處你核心與 Linux 的對應機制。

---

## 15. 本模組檢查清單

- [ ] 理解 EL0~EL3 與四類例外
- [ ] 會寫向量表,懂 128B/2KB 對齊的原因
- [ ] 懂「保存/還原現場」為何必要、如何對稱
- [ ] `struct irq_chip` + `request_irq` 設計完成
- [ ] ARM Generic Timer 週期中斷、tick 規律遞增
- [ ] 完成里程碑 X,對照過真 Linux 的 `entry.S` 與 arch timer
- [ ] 完成作業 4-2、4-3

做完以上,前往 **[模組 5 — 多工與排程](./05-scheduling.md)**。有了計時器心跳,我們就能在每次 tick 時**切換 task**,做出「多個程式同時在跑」的錯覺 —— 這是作業系統最迷人的魔法,也是全課第二個難度高峰。
