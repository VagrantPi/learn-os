#include "types.h"
#include "mmio.h"

#define UART0_DR (PBASE + 0x201000)   /* PL011 UART 資料暫存器 */

/* 極簡輸出:直接把字元塞進 UART 資料暫存器。
 * QEMU 不需初始化就能收;真機需先初始化(模組 2 補) */
static void early_putc(char c)
{
        if (c == '\n')
                early_putc('\r');     /* 終端機習慣:換行要配歸位 */
        mmio_write(UART0_DR, (uint32_t)c);
}

static void early_puts(const char *s)
{
        while (*s)
                early_putc(*s++);
}

void kmain(void)
{
        early_puts("=======================================\n");
        early_puts("  myos: booted into C successfully!\n");
        early_puts("  stack ok, bss cleared, we are alive.\n");
        early_puts("=======================================\n");

        while (1)                     /* 核心不 return,停在這 */
                ;
}
