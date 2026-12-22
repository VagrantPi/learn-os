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
