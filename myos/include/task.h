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
void  sched_enqueue(struct task *t);   /* 模組 6:喚醒的 task 放回 run queue */
void  sched_dump(void);               /* 模組 9:印出所有 task(ps) */
void  task_exit(void);                /* 結束目前的 task(不會返回) */
extern struct task *current;          /* 目前正在跑的 task */

#endif
