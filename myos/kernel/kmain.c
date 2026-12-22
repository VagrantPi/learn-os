#include "types.h"
#include "char_device.h"
#include "kprintf.h"
#include "memory.h"
#include "irq.h"
#include "task.h"
#include "block_device.h"
#include "fat32.h"
#include "framebuffer.h"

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

        /* 模組 10:把主控台換成螢幕。kprintf 一行都不用改 */
        struct char_device *screen = fbcon_init();
        if (!screen) {
                kprintf("fbcon: mailbox call failed\n");
        } else {
                kprintf("fbcon: switching console to framebuffer\n");
                console_set(screen);                      /* ← 就這一行 */
                for (int i = 1; i <= 100; i++)            /* 超過一個畫面(96 列),順便測捲動 */
                        kprintf("scroll test line %d\n", i);
                kprintf("Hello, HDMI! rendered by MY framebuffer console.\n");
                kprintf("kprintf did not change at all.\n");
                console_set(uart);                        /* 再一行換回 UART,shell 繼續用序列埠 */
                kprintf("fbcon: back to UART\n");
        }

        sched_init();
        task_create(shell_task, NULL);
        task_create(bg_worker, NULL);

        timer_init(100);
        local_irq_enable();
        while (1)
                asm volatile("wfi");
}
