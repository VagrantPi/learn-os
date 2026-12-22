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
