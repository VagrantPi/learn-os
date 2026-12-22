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
