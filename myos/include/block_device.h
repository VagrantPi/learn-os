#ifndef _BLOCK_DEVICE_H
#define _BLOCK_DEVICE_H
#include "types.h"

#define BLOCK_SIZE 512               /* 傳統磁區大小 */

/* 通用區塊裝置:對映 Linux 的 block_device_operations */
struct block_device {
        /* 讀/寫第 lba 個區塊(每塊 BLOCK_SIZE bytes)到/從 buf */
        int (*read_block)(struct block_device *dev, uint64_t lba, void *buf);
        int (*write_block)(struct block_device *dev, uint64_t lba, const void *buf);
        void *priv;
};

/* 便利函式:跨多塊讀取任意 byte 範圍 */
int bdev_read(struct block_device *dev, uint64_t offset, void *buf, size_t len);

#endif
