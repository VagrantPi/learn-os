# 模組 2 — UART 與 kprintf(打造你的眼睛)

> **本模組地圖**:模組 1 用寫死的 `early_putc` 證明能輸出。這裡我們**正式初始化 UART 硬體**、把「輸出」抽象成第一個通用介面 `char_device`,並實作整學期的除錯利器 `kprintf`。從此你能印任何東西 —— 這是 OS 開發最重要的一步。
>
> 上承:[模組 1 — 開機到點燈](./01-boot-and-blink.md)。下接:[模組 3 — 記憶體管理](./03-memory.md)。

---

## 1. 學習目標

做完這個模組,你會:

- 理解 **UART(非同步序列埠)** 的原理:baud rate、TX/RX、FIFO、狀態旗標。
- 完整初始化樹莓派的 **PL011 UART**:設定 GPIO 腳位功能、baud rate、開啟收發。
- 設計並實作第一個**通用介面** `struct char_device`,並用 UART 實作它。
- 實作 **`kprintf`**:支援 `%d %u %x %c %s %p`,不依賴任何標準函式庫。
- 讀鍵盤輸入並回顯(echo),為未來的 shell 鋪路。
- 理解這個介面如何對映 Linux 的 `struct file_operations`。

---

## 2. 先備知識

- [模組 1](./01-boot-and-blink.md):MMIO、`mmio_read/write`、專案骨架。
- [`../CONVENTIONS.md`](../CONVENTIONS.md) 第 4 節程式風格(介面用 struct + 函式指標)。

---

## 3. 為什麼 UART 是第一要務(動機:先體驗痛)

模組 1 你若遇到 bug,只能靠「有沒有印出那一行」猜。這太痛了。

**OS 開發的鐵律:先做好輸出,再做別的。** 因為之後每一個功能(記憶體、中斷、排程)出錯時,你唯一的觀察窗口就是「印出來看」。沒有 `kprintf`,除錯像蒙眼開車。

所以這個模組雖然「只是印字」,卻是整學期投資報酬率最高的一步。做完後,你除錯的能力會有質變。

---

## 4. 核心概念:UART 是什麼

**UART**(Universal Asynchronous Receiver/Transmitter,通用非同步收發器)是一種最簡單的序列通訊:兩條線(TX 送、RX 收),一次傳一個 bit,雙方**事先講好速度**(baud rate,如 115200 bps)就能溝通。

```
  樹莓派                         你的電腦/QEMU
 ┌──────┐   TX (GPIO14) ──────►  RX  ┌──────┐
 │ PL011│                            │ 終端 │
 │ UART │   RX (GPIO15) ◄──────  TX  │      │
 └──────┘                            └──────┘
        雙方都設 115200 8N1(8 資料位、無同位、1 停止位)
```

在 QEMU 裡,`-serial stdio` 就是把這條 TX/RX 接到你的終端機。在真機上,你需要一條 **USB 轉 TTL 序列線**接到電腦。

### PL011 vs mini UART(避免踩坑)

樹莓派其實有**兩個** UART:
- **PL011(UART0)**:功能完整、穩定,我們用這個。
- **mini UART(UART1)**:陽春,baud rate 跟 GPU 時脈綁定,容易亂碼。

QEMU `raspi3b` 的 `-serial stdio` 預設接 **PL011**,所以我們一路用 PL011,基底位址 `PBASE + 0x201000`。

### PL011 重要暫存器(offset 從 `PBASE + 0x201000` 起)

| 暫存器 | offset | 用途 |
|---|---|---|
| `DR` | 0x00 | 資料:寫入=送一個字元;讀取=收一個字元 |
| `FR` | 0x18 | 旗標:TXFF(送 FIFO 滿)、RXFE(收 FIFO 空) |
| `IBRD` | 0x24 | baud rate 整數部分 |
| `FBRD` | 0x28 | baud rate 小數部分 |
| `LCRH` | 0x2C | 線路控制:資料位數、FIFO 開關 |
| `CR` | 0x30 | 控制:UART 總開關、TX/RX 開關 |
| `IMSC` | 0x38 | 中斷遮罩(模組 4 才用) |
| `ICR` | 0x44 | 清中斷 |

---

## 5. 動手做(一):UART 驅動

### 5.1 暫存器定義

`drivers/uart_pl011.c`(開頭):
```c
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
```

### 5.2 初始化

```c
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
```

> **為什麼要按這個順序**:先關 UART → 設 GPIO → 設 baud → 設格式 → 再開 UART。改設定時 UART 必須是關的,否則行為未定義。這種「關閉→設定→開啟」的模式,你會在幾乎每個硬體驅動看到。

### 5.3 收發一個字元

```c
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
```

> 這是**輪詢式(polling)** I/O:CPU 原地等硬體。簡單但浪費 CPU。模組 4 學中斷後,可改成「有資料才通知」的中斷式,但現在輪詢就夠。

---

## 6. 動手做(二):第一個通用介面 `char_device`

現在把「輸出/輸入一個字元」抽象成介面。**這是整門課抽象思維的起點。**

`include/char_device.h`:
```c
#ifndef _CHAR_DEVICE_H
#define _CHAR_DEVICE_H

/* 通用字元裝置介面。
 * 任何「一次吐/吞一個字元」的東西都能實作它:
 * UART、未來的 framebuffer console、除錯埠……
 * 對映 Linux 的 struct file_operations。 */
struct char_device {
        int (*putc)(struct char_device *dev, char c);
        int (*getc)(struct char_device *dev);   /* 回傳字元;無資料可阻塞 */
        void *priv;                              /* 各實作的私有資料 */
};

/* 系統目前的主控台(console)。kprintf 往這裡輸出。 */
extern struct char_device *console;

void console_set(struct char_device *dev);

#endif
```

`drivers/uart_pl011.c`(接續,實作介面):
```c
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
```

`kernel/console.c`:
```c
#include "types.h"          /* NULL 定義在這(freestanding 沒有 <stddef.h> 的習慣用法) */
#include "char_device.h"

struct char_device *console = NULL;

void console_set(struct char_device *dev)
{
        console = dev;
}
```

> **抽象的價值,現在就示範一次**:讓學生另外寫一個「假裝置」——例如一個把字元存進固定陣列的 `struct char_device`,把 `console` 指向它,`kprintf` 完全不用改就「印」到陣列裡。親手體會「介面不變,實作可換」。這正是 Linux 驅動模型的精髓。

---

## 7. 動手做(三):`kprintf`

沒有 libc,`printf` 要自己寫。核心是**逐字元掃描格式字串,遇到 `%` 就處理**。

`kernel/kprintf.c`:
```c
#include "types.h"
#include "char_device.h"
#include <stdarg.h>          /* va_list 等:這是編譯器內建,freestanding 也能用 */

static void kputc(char c)
{
        if (console)
                console->putc(console, c);
}

static void kputs(const char *s)
{
        while (*s)
                kputc(*s++);
}

/* 印出一個無號整數,任意進位(base 10 或 16) */
static void kput_uint(uint64_t val, int base, int upper)
{
        char buf[32];
        const char *digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
        int i = 0;

        if (val == 0) {
                kputc('0');
                return;
        }
        while (val) {                 /* 從低位往高位取,存進 buf(反序) */
                buf[i++] = digits[val % base];
                val /= base;
        }
        while (i--)                   /* 反序印出 = 正確順序 */
                kputc(buf[i]);
}

/* 印出有號十進位整數 */
static void kput_int(int64_t val)
{
        if (val < 0) {
                kputc('-');
                /* 不寫 -val:val 是最小負數(INT64_MIN)時 -val 會溢位(未定義行為)。
                 * 轉成無號再從 0 減,結果剛好是它的絕對值 */
                kput_uint(0 - (uint64_t)val, 10, 0);
        } else {
                kput_uint((uint64_t)val, 10, 0);
        }
}

void kprintf(const char *fmt, ...)
{
        va_list ap;
        va_start(ap, fmt);

        for (; *fmt; fmt++) {
                if (*fmt != '%') {
                        kputc(*fmt);
                        continue;
                }
                fmt++;                /* 跳過 '%' 看下一個 */
                switch (*fmt) {
                case 'c':
                        kputc((char)va_arg(ap, int));
                        break;
                case 's':
                        kputs(va_arg(ap, const char *));
                        break;
                case 'd':
                case 'i':
                        kput_int(va_arg(ap, int));
                        break;
                case 'u':
                        kput_uint(va_arg(ap, unsigned int), 10, 0);
                        break;
                case 'x':
                        kput_uint(va_arg(ap, unsigned int), 16, 0);
                        break;
                case 'p':             /* 指標:0x 前綴 + 64-bit 十六進位 */
                        kputs("0x");
                        kput_uint((uint64_t)va_arg(ap, void *), 16, 0);
                        break;
                case 'l':             /* 支援 %ld / %lx(64-bit) */
                        fmt++;
                        if (*fmt == 'd')
                                kput_int(va_arg(ap, int64_t));
                        else if (*fmt == 'x')
                                kput_uint(va_arg(ap, uint64_t), 16, 0);
                        else if (*fmt == 'u')
                                kput_uint(va_arg(ap, uint64_t), 10, 0);
                        break;
                case '%':
                        kputc('%');
                        break;
                default:              /* 不認得的格式,原樣印出 */
                        kputc('%');
                        kputc(*fmt);
                        break;
                }
        }
        va_end(ap);
}
```

`include/kprintf.h`:
```c
#ifndef _KPRINTF_H
#define _KPRINTF_H
void kprintf(const char *fmt, ...);
#endif
```

> **`va_list` 是什麼**:C 的可變參數機制,由編譯器內建(`<stdarg.h>` 在 freestanding 也可用,因為它不牽涉作業系統)。`va_arg(ap, int)` 依序取出參數。這是少數「freestanding 仍可用的標準標頭」之一。

---

## 8. 動手做(四):串起來

`kernel/kmain.c`(改寫模組 1 的版本):
```c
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
```

更新 `Makefile` 的來源檔,並把 `test` 目標的期望輸出換成這個模組的:
```makefile
SRCS_C := kernel/kmain.c kernel/kprintf.c kernel/console.c drivers/uart_pl011.c

# INPUT:自動測試時從序列埠「打」進去的字(\r = Enter),用來驗證回顯
test: kernel8.elf
	INPUT='abc\r' ../tools/qemu-test.sh $< 'myos console up' \
		'int=42  neg=-7  hex=0xdead  ptr=0x80000' \
		'string=hello  char=A  percent=%' 'echo mode' 'abc'
```

---

## 9. 驗收里程碑

`make run` 後應看到:
```
========================================
  myos console up. char_device = 0x...
  int=42  neg=-7  hex=0xdead  ptr=0x80000
  string=hello  char=A  percent=%
========================================
echo mode (type something):
```
接著你打字,字元會即時回顯。**成功條件:格式化輸出正確 + 打字有回顯。** 從這一刻起,你擁有了整學期的「眼睛」與「嘴巴」。

---

## 10. 常見坑與除錯

| 症狀 | 原因 | 解法 |
|---|---|---|
| 完全沒輸出 | GPIO 沒設 ALT0,或 UART 沒 enable | 檢查 `GPFSEL1` 設定與 `CR` 的 bit0/8/9 |
| 印出亂碼 | baud rate 算錯,或誤用 mini UART | 確認 `IBRD=26 FBRD=3`、用的是 PL011(0x201000) |
| QEMU 正常、**真機**亂碼 | 真機 PL011 的參考時脈由韌體決定,舊韌體不是 48MHz | SD 卡的 `config.txt` 加 `init_uart_clock=48000000`(與 `enable_uart=1`) |
| `%d` 印負數變成超大正數 | 取到 unsigned,或 `-val` 溢位(INT_MIN) | 檢查 `kput_int` 的號誌處理 |
| `%s` 當掉 | 傳了 NULL 或非字串 | `kputs` 可加 NULL 檢查 |
| 只能印不能收 | `CR` 沒開 RX(bit9),或 `getc` 讀錯暫存器 | 檢查 `uart_recv` 與 `CR` |
| 換行只換一半(游標沒回行首) | 忘了 `\n` 補 `\r` | 確認 `putc` 對 `\n` 補 `\r` |

> **除錯技巧**:如果連 UART 都不通,退回模組 1 的 `early_putc`(直接寫 DR)確認硬體位址對不對,再逐步加初始化。**二分法**永遠是裸機除錯的好朋友。

---

## 11. 通用接口設計與對映 Linux

你剛建立的 `struct char_device` 是整門課第一個「可替換實作」的介面:

| 你的設計 | Linux 對應 |
|---|---|
| `struct char_device` | `struct file_operations` |
| `dev->putc(dev, c)` | `fops->write(file, buf, ...)` |
| `dev->getc(dev)` | `fops->read(file, buf, ...)` |
| `console` 全域指標 | Linux 的 `console` 子系統 + `printk` |
| `void *priv` | Linux 到處都有的 `void *private_data` |

**去看看**:Bootlin Elixir 搜 `struct file_operations`(在 `include/linux/fs.h`)。你會看到一大串函式指標 —— 和你的 `char_device` 是同一個設計思想,只是欄位多很多。再搜 `printk` —— 那就是 kernel 版的 `kprintf`。你現在寫的,是它們的最小真實版。

---

## 12. 作業

### 作業 2-1(必做):完成 UART + kprintf
實作本模組全部程式碼,通過第 9 節里程碑。
**驗收**:格式化輸出全部正確、回顯可用。

### 作業 2-2(必做):擴充 kprintf
加上 `%b`(二進位)與**欄寬補零**格式 `%08x`(不足 8 位補 0)。
**驗收**:`kprintf("%08x", 0xab)` 印出 `000000ab`;`kprintf("%b", 5)` 印出 `101`。

### 作業 2-3(必做):體會抽象的威力
寫一個 `struct char_device mem_console`,它的 `putc` 把字元存進一個全域 `char log_buf[4096]`。在 `kmain` 裡先把 `console` 指向它印幾行,再切回 UART,把 `log_buf` 內容印出來。
**驗收**:`log_buf` 裡確實有先前印的內容;過程中 `kprintf` 一行都沒改 —— 這就是介面的力量。

### 作業 2-4(挑戰):簡單的行編輯
在回顯迴圈支援退格鍵(收到 `0x7F`/`\b` 時,印 `\b \b` 讓游標退一格並蓋掉字元)。
**驗收**:打字時按退格能刪字。

---

## 13. 本模組檢查清單

- [ ] 理解 UART 原理與 baud rate
- [ ] 知道 PL011 與 mini UART 的差別,且用的是 PL011
- [ ] `uart_init` 的「關閉→設定→開啟」順序懂為什麼
- [ ] 設計出 `struct char_device` 並用 UART 實作它
- [ ] `kprintf` 支援 `%d %u %x %c %s %p`
- [ ] 回顯可用
- [ ] 完成作業 2-3,親手體會「介面不變、實作可換」
- [ ] 看過 Linux 的 `file_operations` 與 `printk`,認得出對映關係

做完以上,前往 **[模組 3 — 記憶體管理](./03-memory.md)**。我們會處理「核心怎麼管理整塊實體記憶體」,實作 `kmalloc/kfree`,並引入 Linux 到處都在用的 `list_head` 與 `container_of`。
