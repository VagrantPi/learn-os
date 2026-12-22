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
