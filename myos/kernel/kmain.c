#include "types.h"
#include "char_device.h"
#include "kprintf.h"
#include "memory.h"

struct char_device *uart_pl011_init(void);

void kmain(void)
{
        struct char_device *uart = uart_pl011_init();
        console_set(uart);
        kprintf("myos: memory module test\n");

        mem_init();

        /* 頁框測試 */
        void *a = page_alloc();
        void *b = page_alloc();
        kprintf("page a=%p b=%p (diff=%ld)\n", a, b, (char *)a - (char *)b);
        page_free(a);
        page_free(b);

        /* kmalloc 測試 */
        char *s = kmalloc(64);
        for (int i = 0; i < 26; i++)
                s[i] = 'A' + i;
        s[26] = 0;
        kprintf("kmalloc str: %s\n", s);
        kprintf("kmalloc aligned16: %s\n",
                ((uintptr_t)s & 15) == 0 ? "yes" : "NO");
        kfree(s);

        /* 壓力測試:反覆配置/釋放不應崩 */
        for (int i = 0; i < 100000; i++) {
                void *p = kmalloc(32 + (i & 63));
                if (!p) { kprintf("OOM at %d\n", i); break; }
                kfree(p);
        }
        kprintf("stress test survived.\n");

        while (1) ;
}
