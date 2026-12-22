#include "types.h"
#include "char_device.h"
#include "kprintf.h"
#include "memory.h"
#include "irq.h"
#include "task.h"
#include "block_device.h"
#include "fat32.h"

struct char_device *uart_pl011_init(void);
void timer_init(unsigned int hz);
void mmu_init(void);
struct block_device *ramdisk_init(void);
void shell_run(void);

/* shell 本身也是一個被排程的 task */
static void shell_task(void *arg)
{
        (void)arg;
        shell_run();
}

/* 背景 task:一直在算,證明 shell 等你打字時,別的 task 照樣在跑(用 ps 看得到) */
static volatile uint64_t bg_count;
static void bg_worker(void *arg)
{
        (void)arg;
        while (1)
                bg_count++;
}

void kmain(void)
{
        struct char_device *uart = uart_pl011_init();
        console_set(uart);
        mem_init();
        mmu_init();
        if (fat32_mount(ramdisk_init()) < 0)
                kprintf("mount failed\n");

        sched_init();
        task_create(shell_task, NULL);
        task_create(bg_worker, NULL);

        timer_init(100);
        local_irq_enable();
        while (1)
                asm volatile("wfi");
}
