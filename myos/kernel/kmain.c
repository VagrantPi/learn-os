#include "types.h"
#include "char_device.h"
#include "kprintf.h"
#include "memory.h"
#include "irq.h"
#include "task.h"
#include "spinlock.h"
#include "semaphore.h"

struct char_device *uart_pl011_init(void);
void timer_init(unsigned int hz);

/* ── 測試一:spinlock + 關中斷,修好模組 5 的競態 ── */
static volatile long counter;
static volatile int done;
static spinlock_t counter_lock = SPINLOCK_INIT;

static void inc_task(void *arg)
{
        (void)arg;
        for (int i = 0; i < 1000000; i++) {
                uint64_t f = local_irq_save();
                spin_lock(&counter_lock);
                long tmp = counter;                      /* 讀 */
                for (volatile int d = 0; d < 50; d++)
                        ;                                /* 和作業 5-3 一樣的空窗 */
                counter = tmp + 1;                       /* 寫:現在整段都在臨界區裡 */
                spin_unlock(&counter_lock);
                local_irq_restore(f);
        }
        done++;
}

/* ── 測試二:semaphore 生產者-消費者 ── */
static struct semaphore items;

static void consumer(void *arg)
{
        (void)arg;
        for (int i = 1; i <= 3; i++) {
                sem_wait(&items);                        /* 沒東西就睡,不佔 CPU */
                kprintf("consumer: got item %d\n", i);
        }
}

static void producer(void *arg)
{
        (void)arg;
        for (int i = 1; i <= 3; i++) {
                for (volatile int d = 0; d < 3000000; d++)
                        ;                                /* 假裝在做事 */
                kprintf("producer: make item %d\n", i);
                sem_post(&items);
        }
}

static void report(void *arg)
{
        (void)arg;
        while (done < 2)
                ;
        kprintf("counter = %ld (expected 2000000)\n", counter);
}

void kmain(void)
{
        struct char_device *uart = uart_pl011_init();
        console_set(uart);
        mem_init();
        sched_init();
        sem_init(&items, 0);
        kprintf("myos: synchronization test\n");

        task_create(consumer, NULL);
        task_create(producer, NULL);
        task_create(inc_task, NULL);
        task_create(inc_task, NULL);
        task_create(report, NULL);

        timer_init(100);
        local_irq_enable();
        while (1)
                asm volatile("wfi");
}
