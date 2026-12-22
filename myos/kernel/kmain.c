#include "types.h"
#include "char_device.h"
#include "kprintf.h"
#include "memory.h"
#include "irq.h"

struct char_device *uart_pl011_init(void);
void timer_init(unsigned int hz);

void kmain(void)
{
        struct char_device *uart = uart_pl011_init();
        console_set(uart);
        mem_init();
        kprintf("myos: interrupt module\n");

        timer_init(100);            /* 每秒 100 次中斷 */
        local_irq_enable();         /* 打開 CPU 對 IRQ 的總開關 */

        kprintf("waiting for timer ticks...\n");
        while (1)
                asm volatile("wfi"); /* Wait For Interrupt:沒事就省電睡,有中斷才醒 */
}
