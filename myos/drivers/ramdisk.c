#include "block_device.h"

/* ramdisk:一塊記憶體當磁碟。fat.img 用 objcopy 嵌進核心(見 Makefile) */
extern uint8_t _binary_fat_img_start[];   /* 由 llvm-objcopy 產生的符號 */
extern uint8_t _binary_fat_img_end[];

static int rd_read(struct block_device *dev, uint64_t lba, void *buf)
{
        (void)dev;
        uint8_t *src = _binary_fat_img_start + lba * BLOCK_SIZE;
        if (src + BLOCK_SIZE > _binary_fat_img_end)
                return -1;                     /* 超出磁碟範圍 */
        for (int i = 0; i < BLOCK_SIZE; i++)
                ((uint8_t *)buf)[i] = src[i];
        return 0;
}

static struct block_device ramdisk = { .read_block = rd_read };

struct block_device *ramdisk_init(void)
{
        return &ramdisk;
}
