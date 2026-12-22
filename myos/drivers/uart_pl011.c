#include "types.h"
#include "mmio.h"
#include "char_device.h"

#define UART0_BASE (PBASE + 0x201000)
#define UART0_DR   (UART0_BASE + 0x00)
#define UART0_FR   (UART0_BASE + 0x18)
#define UART0_IBRD (UART0_BASE + 0x24)
#define UART0_FBRD (UART0_BASE + 0x28)
#define UART0_LCRH (UART0_BASE + 0x2C)
#define UART0_CR   (UART0_BASE + 0x30)
#define UART0_IMSC (UART0_BASE + 0x38)
#define UART0_ICR  (UART0_BASE + 0x44)

/* FR 旗標 */
#define FR_TXFF (1 << 5)   /* 送 FIFO 滿 → 不能再塞 */
#define FR_RXFE (1 << 4)   /* 收 FIFO 空 → 沒東西可讀 */

/* GPIO(設定腳位功能用) */
#define GPFSEL1   (PBASE + 0x200004)
#define GPPUD     (PBASE + 0x200094)
#define GPPUDCLK0 (PBASE + 0x200098)

/* 短暫忙等,給硬體時間反應 */
static void delay(int count)
{
        while (count--)
                asm volatile("nop");
}

void uart_init(void)
{
        /* 1) 先關閉 UART,改設定時才安全 */
        mmio_write(UART0_CR, 0);

        /* 2) 把 GPIO14、GPIO15 設為 ALT0(= PL011 的 TX/RX 功能) */
        uint32_t sel = mmio_read(GPFSEL1);
        sel &= ~((7 << 12) | (7 << 15));   /* 清 GPIO14(bit12-14)、GPIO15(bit15-17) */
        sel |=  ((4 << 12) | (4 << 15));   /* 100 = ALT0 */
        mmio_write(GPFSEL1, sel);

        /* 3) 關閉這兩支腳的上下拉電阻(序列線不需要) */
        mmio_write(GPPUD, 0);
        delay(150);
        mmio_write(GPPUDCLK0, (1 << 14) | (1 << 15));
        delay(150);
        mmio_write(GPPUDCLK0, 0);

        /* 4) 設定 baud rate = 115200
         *    UART 參考時脈假設 48MHz(QEMU/真機常見)
         *    divider = 48e6 / (16 * 115200) = 26.0416...
         *    IBRD = 整數 26;FBRD = round(0.0416*64) = 3
         */
        mmio_write(UART0_ICR, 0x7FF);      /* 清所有中斷 */
        mmio_write(UART0_IBRD, 26);
        mmio_write(UART0_FBRD, 3);

        /* 5) LCRH:8 資料位(bit5-6=11),開啟 FIFO(bit4) */
        mmio_write(UART0_LCRH, (1 << 4) | (1 << 5) | (1 << 6));

        /* 6) 開啟 UART:bit0=UART enable, bit8=TX enable, bit9=RX enable */
        mmio_write(UART0_CR, (1 << 0) | (1 << 8) | (1 << 9));
}

/* 送一個字元:等到送 FIFO 有空位再塞 */
static void uart_send(char c)
{
        while (mmio_read(UART0_FR) & FR_TXFF)
                ;                          /* 忙等:FIFO 滿就等 */
        mmio_write(UART0_DR, (uint32_t)c);
}

/* 收一個字元:等到收 FIFO 有東西再讀 */
static char uart_recv(void)
{
        while (mmio_read(UART0_FR) & FR_RXFE)
                ;                          /* 忙等:FIFO 空就等 */
        return (char)(mmio_read(UART0_DR) & 0xFF);
}

static int uart_dev_putc(struct char_device *dev, char c)
{
        (void)dev;
        if (c == '\n')
                uart_send('\r');           /* 終端習慣:LF 前補 CR */
        uart_send(c);
        return 0;
}

static int uart_dev_getc(struct char_device *dev)
{
        (void)dev;
        return uart_recv();
}

/* 把 UART 包成一個 char_device 物件 */
static struct char_device uart_cdev = {
        .putc = uart_dev_putc,
        .getc = uart_dev_getc,
        .priv = NULL,
};

/* 對外:初始化 UART 並回傳它的 char_device */
struct char_device *uart_pl011_init(void)
{
        uart_init();
        return &uart_cdev;
}
