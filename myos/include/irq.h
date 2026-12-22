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

#endif
