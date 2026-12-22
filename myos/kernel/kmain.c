#include "types.h"
#include "char_device.h"
#include "kprintf.h"

struct char_device *uart_pl011_init(void);

void kmain(void)
{
        /* 1) 初始化 UART 並設為系統主控台 */
        struct char_device *uart = uart_pl011_init();
        console_set(uart);

        /* 2) 現在可以盡情印了 */
        kprintf("========================================\n");
        kprintf("  myos console up. char_device = %p\n", (void *)uart);
        kprintf("  int=%d  neg=%d  hex=0x%x  ptr=%p\n",
                42, -7, 0xdead, (void *)0x80000);
        kprintf("  string=%s  char=%c  percent=%%\n", "hello", 'A');
        kprintf("========================================\n");

        /* 3) 回顯:讀鍵盤,原樣印回去(在終端機按 Ctrl-C 結束 QEMU) */
        kprintf("echo mode (type something):\n");
        while (1) {
                int c = console->getc(console);
                console->putc(console, (char)c);   /* echo */
                if (c == '\r')
                        console->putc(console, '\n');
        }
}
