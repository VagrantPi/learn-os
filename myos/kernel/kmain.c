#include "types.h"
#include "char_device.h"
#include "kprintf.h"
#include "memory.h"
#include "irq.h"
#include "task.h"

struct char_device *uart_pl011_init(void);
void timer_init(unsigned int hz);
void mmu_init(void);
void start_user(void *arg);          /* kernel/user.c:降到 EL0 跑第 arg 個使用者程式 */

/* 核心 task:證明使用者程式出錯被殺掉後,核心照常運作 */
static void watcher(void *arg)
{
        (void)arg;
        for (volatile long d = 0; d < 20000000; d++)
                ;
        kprintf("kernel: still alive after user fault\n");
}

void kmain(void)
{
        struct char_device *uart = uart_pl011_init();
        console_set(uart);
        mem_init();

        mmu_init();
        uint64_t sctlr;
        asm volatile("mrs %0, sctlr_el1" : "=r"(sctlr));
        kprintf("mmu: enabled (SCTLR_EL1.M=%lu)\n", sctlr & 1);   /* 能印出來 = UART(device)映射正確 */

        sched_init();
        kprintf("myos: syscall test\n");
        task_create(start_user, (void *)0);   /* user_hello:走 syscall 印字 */
        task_create(start_user, (void *)1);   /* user_bad:直接碰 UART,應被擋 */
        task_create(watcher, NULL);

        timer_init(100);                      /* tick 有在跑 = 0x40000000 本地中斷控制器映射正確 */
        local_irq_enable();
        while (1)
                asm volatile("wfi");
}
