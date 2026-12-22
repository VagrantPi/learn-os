#include "types.h"
#include "mmio.h"
#include "framebuffer.h"

#define MBOX_BASE   (PBASE + 0xB880)
#define MBOX_READ   (MBOX_BASE + 0x00)
#define MBOX_STATUS (MBOX_BASE + 0x18)
#define MBOX_WRITE  (MBOX_BASE + 0x20)
#define MBOX_FULL   0x80000000
#define MBOX_EMPTY  0x40000000

/* 16-byte 對齊的訊息緩衝區 */
static volatile uint32_t __attribute__((aligned(16))) mbox[36];

static int mbox_call(uint8_t ch)
{
        uint32_t addr = ((uint32_t)(uintptr_t)mbox & ~0xF) | (ch & 0xF);
        while (mmio_read(MBOX_STATUS) & MBOX_FULL) ;
        mmio_write(MBOX_WRITE, addr);
        while (1) {
                while (mmio_read(MBOX_STATUS) & MBOX_EMPTY) ;
                if (mmio_read(MBOX_READ) == addr)
                        return mbox[1] == 0x80000000;   /* 回應成功碼 */
        }
}


int fb_init(struct framebuffer *fb)
{
        int i = 0;
        mbox[i++] = 0;              /* size,稍後填 */
        mbox[i++] = 0;              /* request */
        mbox[i++] = 0x48003; mbox[i++] = 8; mbox[i++] = 8; mbox[i++] = 1024; mbox[i++] = 768; /* set phys w/h */
        mbox[i++] = 0x48004; mbox[i++] = 8; mbox[i++] = 8; mbox[i++] = 1024; mbox[i++] = 768; /* set virt w/h */
        mbox[i++] = 0x48005; mbox[i++] = 4; mbox[i++] = 4; mbox[i++] = 32;                     /* set depth */
        mbox[i++] = 0x40001; mbox[i++] = 8; mbox[i++] = 8; mbox[i++] = 4096; mbox[i++] = 0;    /* alloc fb → 回位址,pitch */
        mbox[i++] = 0x40008; mbox[i++] = 4; mbox[i++] = 4; mbox[i++] = 0;                      /* get pitch */
        mbox[i++] = 0;             /* end tag */
        mbox[0] = i * 4;

        if (!mbox_call(8))
                return -1;
        fb->ptr    = (uint32_t *)(uintptr_t)(mbox[19] & 0x3FFFFFFF);   /* fb 位址(去掉 GPU 別名) */
        fb->pitch  = mbox[24];
        fb->width  = 1024;
        fb->height = 768;
        return 0;
}
