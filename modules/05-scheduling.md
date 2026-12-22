# 模組 5 — 多工與排程(同時做很多事的錯覺)

> **本模組地圖**:有了計時器心跳(模組 4),我們就能在每次 tick 奪回控制權、**切換 task**,做出「多個程式同時在跑」的錯覺。這是作業系統最核心的魔法。我們先做**協作式**多工(task 主動讓出),再升級成**搶佔式**(計時器強制切換)。
>
> 上承:[模組 4 — 例外/中斷/計時器](./04-exceptions-irq-timer.md)。下接:[模組 6 — 同步原語](./06-synchronization.md)。

---

## 1. 學習目標

做完這個模組,你會:

- 理解 **task/thread** 的本質:一個執行流 = 一組暫存器現場 + 一個堆疊。
- 理解**上下文切換(context switch)** 的原理與實作(存 A 的現場、載 B 的現場)。
- 會寫 AArch64 的 `cpu_switch_to` 組語。
- 用 `list_head` 建 **run queue**,實作可替換的 `struct scheduler`(round-robin)。
- 從**協作式**(`yield`)升級到**搶佔式**(計時器觸發 `schedule`)。
- 理解為何搶佔式引出「共享資料競態」問題(帶到模組 6)。

---

## 2. 先備知識

- [模組 3](./03-memory.md):`page_alloc`(配 task 堆疊)、`list.h`(run queue)。
- [模組 4](./04-exceptions-irq-timer.md):計時器中斷(搶佔的觸發源)。
- 對「暫存器、堆疊、函式呼叫如何用堆疊」要有感(模組 0)。

---

## 3. 核心概念一:一個 task 是什麼

直覺上「同時跑很多程式」很神奇,但單核 CPU 一次只能執行一條指令流。OS 的魔法是**快速輪流**:跑 A 一下下 → 存下 A 的狀態 → 換 B 的狀態 → 跑 B 一下下 → …… 切換夠快,看起來就像同時在跑。

那「A 的狀態」是什麼?就兩樣:
1. **暫存器現場**:CPU 內所有暫存器的值(尤其 PC 決定下一條指令、SP 決定用哪個堆疊)。
2. **堆疊**:A 的區域變數、呼叫鏈。

所以一個 task 的最小定義就是:**一組保存的暫存器 + 一塊自己的堆疊**。

```c
/* AArch64:上下文切換只需存「被呼叫者保存(callee-saved)」暫存器,
 * 因為切換發生在一次函式呼叫裡,caller-saved 的已由編譯器處理。 */
struct cpu_context {
        uint64_t x19, x20, x21, x22, x23, x24, x25, x26, x27, x28;
        uint64_t fp;    /* x29 frame pointer */
        uint64_t sp;    /* stack pointer */
        uint64_t pc;    /* 下次從哪裡繼續(存在 lr/x30 的位置) */
};
```

---

## 4. 核心概念二:上下文切換

切換就是「把當前暫存器存進 prev 的 `cpu_context`,再把 next 的 `cpu_context` 載進暫存器」。做完後,CPU 的 SP、PC 都變成 next 的,自然就「繼續執行 next 上次停的地方」。

```
   切換前:CPU 正在跑 task A
   ┌─────────┐
   │ 暫存器  │──存──►  A.cpu_context
   └─────────┘
   ┌─────────┐
   │ 暫存器  │◄─載──   B.cpu_context
   └─────────┘
   切換後:CPU 就在跑 task B 了(SP/PC 都是 B 的)
```

**為什麼只存 x19~x28、fp、sp、lr**:上下文切換寫成一個普通函式 `cpu_switch_to()`。依 AArch64 呼叫慣例,caller-saved 暫存器(x0~x18)在呼叫函式時本來就可能被破壞,呼叫者已自行保存;我們只需存 callee-saved(x19~x28)加 fp/sp/lr。這和 Linux `__switch_to` 存的東西完全一致。

---

## 5. 動手做(一):`task.h` 與 `context.S`

`include/task.h`:
```c
#ifndef _TASK_H
#define _TASK_H
#include "types.h"
#include "list.h"

struct cpu_context {
        uint64_t x19, x20, x21, x22, x23, x24, x25, x26, x27, x28;
        uint64_t fp, sp, pc;
};

enum task_state { TASK_RUNNING, TASK_READY, TASK_ZOMBIE };

struct task {
        struct cpu_context context;   /* 必須是第一個成員!組語用固定偏移存取 */
        enum task_state state;
        int pid;
        int64_t counter;              /* 搶佔用:還能跑幾個 tick */
        struct list_head run_list;    /* 掛在 run queue 上 */
};

typedef void (*task_fn)(void *);

void  sched_init(void);
struct task *task_create(task_fn fn, void *arg);
void  schedule(void);                 /* 主動讓出 / 由計時器呼叫 */
void  timer_tick(void);               /* 每次計時器中斷呼叫,做搶佔 */
extern struct task *current;          /* 目前正在跑的 task */

#endif
```

> **注意**:`cpu_context` 必須是 `struct task` 的**第一個成員**,因為 `cpu_switch_to` 用「task 指標 + 固定偏移」直接存取 context。這是組語與 C 協作的常見約定。

`arch/aarch64/context.S`:
```asm
/* void cpu_switch_to(struct task *prev, struct task *next)
 *   x0 = prev, x1 = next
 *   context 在 task 結構最前面,偏移量與 struct cpu_context 一致 */
.global cpu_switch_to
cpu_switch_to:
        mov     x10, #0              // context 從 offset 0 開始
        add     x8, x0, x10          // x8 = &prev->context
        mov     x9, sp
        // 存 prev 的 callee-saved
        stp     x19, x20, [x8], #16
        stp     x21, x22, [x8], #16
        stp     x23, x24, [x8], #16
        stp     x25, x26, [x8], #16
        stp     x27, x28, [x8], #16
        stp     x29, x9,  [x8], #16  // fp, sp
        str     x30,      [x8]       // pc = 返回位址(lr)
        // 載 next 的 callee-saved
        add     x8, x1, x10          // x8 = &next->context
        ldp     x19, x20, [x8], #16
        ldp     x21, x22, [x8], #16
        ldp     x23, x24, [x8], #16
        ldp     x25, x26, [x8], #16
        ldp     x27, x28, [x8], #16
        ldp     x29, x9,  [x8], #16
        ldr     x30,      [x8]
        mov     sp, x9
        ret                          // 跳到 next 的 pc(x30)

/* 新 task 第一次被切入時,pc 指到這裡。
 * task_create 事先把要跑的函式放 x19、參數放 x20。 */
.global ret_from_fork
ret_from_fork:
        msr     daifclr, #2          // 新 task 是在「中斷關著」時被切進來的,第一次開跑要打開 IRQ
        mov     x0, x20              // arg
        blr     x19                  // 呼叫 task 函式
        bl      task_exit            // 函式返回 → 結束這個 task
```

---

## 6. 動手做(二):建立 task 與排程器

`kernel/sched.c`:
```c
#include "task.h"
#include "memory.h"
#include "kprintf.h"
#include "irq.h"

extern void cpu_switch_to(struct task *prev, struct task *next);
extern void ret_from_fork(void);

#define TASK_QUANTUM 5               /* 每個 task 一次可跑幾個 tick */

static struct list_head run_queue;
static int next_pid = 1;
struct task *current;

/* idle task:沒別的可跑時跑它 */
static struct task idle_task;

void sched_init(void)
{
        list_init(&run_queue);
        idle_task.pid = 0;
        idle_task.state = TASK_RUNNING;
        idle_task.counter = TASK_QUANTUM;
        current = &idle_task;         /* 開機這條執行流就是 idle */
}

struct task *task_create(task_fn fn, void *arg)
{
        struct task *t = kmalloc(sizeof(*t));
        void *stack = page_alloc();   /* 給它一頁當堆疊 */
        if (!t || !stack)
                return NULL;

        t->pid = next_pid++;
        t->state = TASK_READY;
        t->counter = TASK_QUANTUM;

        /* 設定初始現場:第一次被切入時從 ret_from_fork 開始 */
        for (uint64_t *p = (uint64_t *)&t->context; p < (uint64_t *)(&t->context + 1); p++)
                *p = 0;
        t->context.x19 = (uint64_t)fn;    /* ret_from_fork 會 blr x19 */
        t->context.x20 = (uint64_t)arg;
        t->context.pc  = (uint64_t)ret_from_fork;
        t->context.sp  = (uint64_t)stack + PAGE_SIZE;  /* 堆疊由高往低長 */

        list_add_tail(&t->run_list, &run_queue);
        return t;
}

/* round-robin:從 run queue 頭拿一個,把 current 放回尾 */
static struct task *pick_next(void)
{
        if (list_empty(&run_queue))
                return &idle_task;
        struct task *next = list_entry(run_queue.next, struct task, run_list);
        list_del(&next->run_list);
        return next;
}

void schedule(void)
{
        /* 切換過程不能被中斷打斷。用 save/restore 而不是 disable/enable:
         * schedule 可能是從計時器中斷裡呼叫的,那時中斷本來就該關著,
         * 若在這裡無條件打開,會在中斷處理途中又被中斷(巢狀),很難除錯。 */
        uint64_t flags = local_irq_save();
        struct task *prev = current;
        struct task *next = pick_next();

        if (prev != &idle_task && prev->state != TASK_ZOMBIE) {
                prev->state = TASK_READY;
                list_add_tail(&prev->run_list, &run_queue);  /* 放回隊尾 */
        }
        next->state = TASK_RUNNING;
        next->counter = TASK_QUANTUM;
        current = next;

        if (prev != next)
                cpu_switch_to(prev, next);
        /* 走到這裡時,已經是「prev 下次被切回來」了;恢復它自己當初的中斷狀態 */
        local_irq_restore(flags);
}

/* 每次計時器中斷呼叫:扣時間片,用完就換人(搶佔) */
void timer_tick(void)
{
        if (--current->counter <= 0) {
                current->counter = TASK_QUANTUM;
                schedule();
        }
}

void task_exit(void)
{
        current->state = TASK_ZOMBIE;
        kprintf("task %d exited\n", current->pid);
        schedule();                   /* 永不返回 */
        while (1) ;
}
```

在 `timer_isr`(模組 4)的最後加一行 `timer_tick();`(並 `#include "task.h"`),搶佔就接上了。

### ⚠️ 搶佔的隱藏陷阱:中斷裡切換 task

搶佔時的呼叫鏈是:`el1_irq`(`kernel_entry`)→ `irq_handler` → `timer_isr` → `timer_tick` → `schedule` → `cpu_switch_to`。也就是說,**task A 是「在中斷處理途中」被換走的**,它要等下次被切回來,才會走完 `kernel_exit` 的 `eret`。

問題在 `eret` 用的是 `ELR_EL1`(要回去的位址)和 `SPSR_EL1`(要恢復的狀態)。這兩個是**全 CPU 只有一份**的暫存器 —— A 被換走後,B 被中斷時它們就被改寫成 B 的值了。如果 `kernel_entry` 沒把它們存進 A 自己的堆疊,A 回來時就會 `eret` 到 **B 的 PC**(帶著 A 的暫存器)。

所以模組 4 的 `kernel_entry/kernel_exit` 必須連 `ELR_EL1`、`SPSR_EL1` 一起存/還原(本教材的版本已經包含)。

> **實測**:用缺少這兩行的舊版跑三個**相同**的 worker,看起來完全正常 —— 因為大家跑的是同一段程式碼,跳錯人也「剛好」接得上。把其中一個換成**不同的函式**,立刻會看到 A、B 的輸出消失,全都在跑那個不同的函式。這是「測試案例太單純而藏住 bug」的經典例子。

另外兩個配套:
- `schedule()` 用 `local_irq_save/restore`(定義在 `irq.h`),不在中斷處理途中無條件打開中斷。
- 新 task 是在「中斷關著」時第一次被切入的,所以 `ret_from_fork` 開頭要 `msr daifclr, #2` 打開中斷,否則它跑起來之後就再也不會被搶佔。

---

## 7. 動手做(三):測試

`kernel/kmain.c`:
```c
#include "types.h"
#include "char_device.h"
#include "kprintf.h"
#include "memory.h"
#include "irq.h"
#include "task.h"

struct char_device *uart_pl011_init(void);
void timer_init(unsigned int hz);

static void worker(void *arg)
{
        const char *name = arg;
        for (int i = 0; i < 1000000000; i++) {
                if (i % 20000000 == 0)
                        kprintf("[%s] i=%d (pid=%d)\n", name, i, current->pid);
        }
}

void kmain(void)
{
        struct char_device *uart = uart_pl011_init();
        console_set(uart);
        mem_init();
        sched_init();
        kprintf("myos: scheduler test\n");

        task_create(worker, "A");
        task_create(worker, "B");
        task_create(worker, "C");

        timer_init(100);
        local_irq_enable();

        /* idle:沒事就睡,靠搶佔切到 worker */
        while (1)
                asm volatile("wfi");
}
```

---

## 8. 驗收里程碑

**協作式版本**(先不呼叫 `timer_init`,在 `worker` 印完那行後加 `schedule();` 主動讓出):三個 worker 輪流印,順序規律。

> 注意:協作式版本裡 `kmain` 最後的迴圈要改成 `while (1) schedule();`。原本的 `wfi` 會讓 idle 睡著等中斷,但沒有計時器就沒有中斷,idle 永遠不會讓出 CPU,worker 一個都跑不起來(實測如此)。

**搶佔式版本**(接上 `timer_tick`,worker 不主動讓出):你會看到 A、B、C 的輸出**交錯出現**,即使 worker 從沒主動讓出 —— 計時器強制把 CPU 從一個 task 搶走給下一個。

```
[A] i=0 (pid=1)
[B] i=0 (pid=2)
[C] i=0 (pid=3)
[A] i=20000000 (pid=1)
[B] i=20000000 (pid=2)
...
```
**成功條件:三個 task 交錯推進,沒有任何一個餓死。** 你剛做出了搶佔式多工 —— 現代作業系統的核心。

---

## 9. 常見坑與除錯

| 症狀 | 原因 | 解法 |
|---|---|---|
| 第一次切到新 task 就當機 | 初始 context 設錯,或 `ret_from_fork` 沒設好 x19/x20 | 檢查 `context.pc/sp/x19/x20` |
| 切換後堆疊爆掉 | `sp` 設成堆疊底而非頂,或忘了 `+ PAGE_SIZE` | 堆疊由高往低長,`sp = stack + PAGE_SIZE` |
| 只跑第一個 task,不切換 | `timer_tick` 沒接進 ISR,或沒開中斷 | 確認 `timer_isr` 尾呼叫 `timer_tick` |
| 偶發隨機當機 | `schedule` 中途被中斷(競態) | `schedule` 內要 `local_irq_disable/enable` 包住 |
| `cpu_context` 存取到錯位址 | 它不是 `struct task` 第一個成員 | 確認 context 在最前面 |
| task 結束後亂跑 | 沒接 `task_exit` | `ret_from_fork` 尾要 `bl task_exit` |
| 某個 task 跑去執行**別人的程式碼** | `kernel_entry` 沒存 `ELR_EL1/SPSR_EL1` | 見第 6 節「搶佔的隱藏陷阱」 |
| 新 task 一跑就霸佔 CPU、不再被搶佔 | `ret_from_fork` 沒打開中斷 | 開頭加 `msr daifclr, #2` |
| 協作式版本一個 worker 都沒跑 | idle 在 `wfi` 睡著,沒人呼叫 `schedule` | idle 迴圈改 `while (1) schedule();` |

> **除錯技巧**:在 `cpu_switch_to` 進入時、`schedule` 裡各印一行 `prev->pid → next->pid`,把切換軌跡可視化。切換 bug 幾乎都靠「畫出切換序列」來抓。GDB 在 `cpu_switch_to` 下中斷點,單步看 sp/pc 變化。

---

## 10. 為什麼這會引出「競態」問題(預告模組 6)

搶佔式一旦上線,災難的種子也埋下了:計時器**隨時**可能打斷一個 task。想像兩個 task 都執行:
```c
counter = counter + 1;   /* 讀 counter → 加 1 → 寫回 */
```
若 task A 讀了 `counter`(值 5)還沒寫回,就被搶佔換到 task B,B 也讀 5、加成 6 寫回;A 回來把它記得的 6 寫回 —— **加了兩次卻只 +1**。這叫**競態(race condition)**。

模組 6 就是要解決這個問題(關中斷、spinlock、鎖)。這個模組先讓你**親眼製造出這個 bug**,痛過才懂為何需要同步。

---

## 11. 通用接口設計與對映 Linux

| 你的設計 | Linux 對應 |
|---|---|
| `struct task` | `struct task_struct` |
| `struct cpu_context` | `struct cpu_context`(`arch/arm64`) |
| `cpu_switch_to` | **同名** `cpu_switch_to` / `__switch_to` |
| `schedule()` | **同名** `schedule()` |
| `ret_from_fork` | **同名** `ret_from_fork` |
| run queue (list_head) | `struct rq` + 排程類別 |
| round-robin | Linux 的 CFS(更複雜,但「挑下一個該跑的」本質相同) |

**去看看**:Bootlin Elixir 搜 `cpu_switch_to`(`arch/arm64/kernel/entry.S`)—— 你會看到和你 `context.S` **幾乎一樣**的 `stp x19,x20,...`。搜 `ret_from_fork`、`schedule` —— 名字都對得上。Linux 的 CFS 排程器複雜很多,但「保存/還原現場 + 挑下一個」的骨架,你已經親手做過了。

---

## 12. 作業

### 作業 5-1(必做):協作式 + 搶佔式都跑通
先做協作式(worker 主動 `schedule`),再做搶佔式(計時器強制),通過第 8 節里程碑。
**驗收**:兩版都能三 task 交錯不餓死。

### 作業 5-2(必做):加上優先權
給 `struct task` 一個 `priority`,改 `pick_next` 讓高優先權的 task 拿到更多時間片(例如 `counter = TASK_QUANTUM * priority`)。
**驗收**:高優先權 task 明顯印得比較頻繁;能解釋你的策略。

### 作業 5-3(必做):親手製造競態
建兩個 task 都對同一個全域 `volatile long counter` 做一百萬次遞增,最後印 `counter`。觀察結果**小於** 200 萬。

實測提醒:直接寫 `counter++` 跑一百萬次,結果**剛好是 2000000** —— 一百萬次遞增在一個時間片(50ms)內就跑完了,根本沒被搶佔到。要讓競態現形,把「讀」和「寫」拆開,中間刻意拉長空窗:
```c
volatile long counter;

static void inc_task(void *arg)
{
        (void)arg;
        for (int i = 0; i < 1000000; i++) {
                long tmp = counter;              /* 1) 讀 */
                for (volatile int d = 0; d < 50; d++)
                        ;                        /* 刻意拉長「讀」與「寫」之間的空窗 */
                counter = tmp + 1;               /* 2) 寫 */
        }
}
```
參考解實測(`make run-icount`):`counter = 1000000`,整整少了一半。
**驗收**:重現競態、結果偏小;寫下你對「為什麼會這樣」的分析(帶進模組 6)。提示:為什麼不是隨機少一點,而是剛好少一半?(想想被搶佔的那一刻,另一個 task 的整個時間片做了什麼,回來時又把什麼寫回去。)

### 作業 5-4(挑戰):`sleep(ticks)`
實作 `task_sleep(n)`:把 task 移出 run queue、記下喚醒時間(`jiffies + n`),計時器 tick 時檢查、到時放回。
**驗收**:一個 task 睡 2 秒期間不佔 CPU,時間到自動恢復。

---

## 13. 本模組檢查清單

- [ ] 理解 task = 暫存器現場 + 堆疊
- [ ] 懂上下文切換為何只存 callee-saved
- [ ] `cpu_switch_to` 與 `ret_from_fork` 會寫也看得懂
- [ ] round-robin run queue(用 list_head)完成
- [ ] 協作式與搶佔式都跑通、三 task 不餓死
- [ ] 完成作業 5-3,親眼製造出競態
- [ ] 看過 Linux 的 `cpu_switch_to`/`schedule`,認得出對映

做完以上,前往 **[模組 6 — 同步原語](./06-synchronization.md)**。我們會解決你剛製造出來的競態,學會關中斷、spinlock、mutex,並完成 ★ 里程碑 Y:**寫一個真正的 Linux 核心模組(LKM)**。
