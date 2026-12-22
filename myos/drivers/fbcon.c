#include "framebuffer.h"

extern const uint8_t font8x8[128][8];   /* drivers/font8x8.c */

#define FG 0xFFFFFFFF                   /* 白字 */
#define BG 0x00000000                   /* 黑底 */

static struct framebuffer fb;
static int cur_x, cur_y;                /* 游標位置,以「字元格」為單位 */
static int cols, rows;                  /* 一個畫面幾欄、幾列字 */

static void fb_pixel(int x, int y, uint32_t rgba)
{
        uint32_t *p = (uint32_t *)((uint8_t *)fb.ptr + y * fb.pitch) + x;
        *p = rgba;
}

static void fb_char(int cx, int cy, char c, uint32_t fg)
{
        const uint8_t *g = font8x8[(int)c & 0x7F];
        for (int row = 0; row < 8; row++)
                for (int col = 0; col < 8; col++)
                        fb_pixel(cx * 8 + col, cy * 8 + row,
                                 (g[row] & (1 << col)) ? fg : BG);   /* 背景也畫,覆蓋掉舊字 */
}

/* 整個畫面往上捲一列字(8 像素),最後一列清空 */
static void fb_scroll(void)
{
        uint32_t words = fb.pitch / 4;
        uint32_t *dst = fb.ptr;
        uint32_t *src = fb.ptr + 8 * words;
        for (uint32_t i = 0; i < (fb.height - 8) * words; i++)
                dst[i] = src[i];
        for (uint32_t i = (fb.height - 8) * words; i < fb.height * words; i++)
                dst[i] = BG;
}

static int fbcon_putc(struct char_device *dev, char c)
{
        (void)dev;
        if (c == '\n') {
                cur_x = 0;
                cur_y++;
        } else if (c == '\b') {
                if (cur_x > 0)
                        cur_x--;
        } else if (c != '\r') {
                fb_char(cur_x, cur_y, c, FG);
                cur_x++;
        }
        if (cur_x >= cols) {
                cur_x = 0;
                cur_y++;
        }
        if (cur_y >= rows) {                    /* 超出畫面:捲動,而不是寫到 framebuffer 外面 */
                fb_scroll();
                cur_y = rows - 1;
        }
        return 0;
}

/* 螢幕沒有鍵盤輸入,getc 一律回傳 -1(不能是 NULL:有人呼叫就會跳到位址 0) */
static int fbcon_getc(struct char_device *dev)
{
        (void)dev;
        return -1;
}

static struct char_device fbcon = { .putc = fbcon_putc, .getc = fbcon_getc };

struct char_device *fbcon_init(void)
{
        if (fb_init(&fb) < 0)
                return NULL;
        cols = fb.width / 8;
        rows = fb.height / 8;
        return &fbcon;
}
