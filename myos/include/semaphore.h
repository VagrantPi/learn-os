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
