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
