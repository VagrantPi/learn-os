#define UART0_DR   0x3F201000     // PL011 UART 資料暫存器(RPi3)
static void putc(char c)
{
        *(volatile unsigned int *)UART0_DR = c;
}
void kmain(void)
{
        const char *s = "Hello from bare metal!\n";
        while (*s)
                putc(*s++);
        while (1)
                ;                // 印完就停在這
}
