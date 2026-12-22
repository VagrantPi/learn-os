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
