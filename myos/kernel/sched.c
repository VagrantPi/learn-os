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

/* 把一個被喚醒的 task 放回 run queue(呼叫者要先關中斷) */
void sched_enqueue(struct task *t)
{
        list_add_tail(&t->run_list, &run_queue);
}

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
