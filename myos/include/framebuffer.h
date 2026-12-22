#ifndef _FRAMEBUFFER_H
#define _FRAMEBUFFER_H
#include "types.h"
#include "char_device.h"

struct framebuffer {
        uint32_t *ptr;                   /* GPU 給的畫面記憶體 */
        uint32_t width, height;          /* 像素 */
        uint32_t pitch;                  /* 每一列佔幾 bytes(可能大於 width*4) */
};

int fb_init(struct framebuffer *fb);     /* drivers/mailbox.c:向 GPU 要一塊 framebuffer */
struct char_device *fbcon_init(void);    /* drivers/fbcon.c:把螢幕包成 char_device */

#endif
