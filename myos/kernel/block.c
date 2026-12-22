#include "block_device.h"

int bdev_read(struct block_device *dev, uint64_t offset, void *buf, size_t len)
{
        uint8_t tmp[BLOCK_SIZE];
        uint8_t *out = buf;
        while (len) {
                uint64_t lba = offset / BLOCK_SIZE;
                uint32_t off = offset % BLOCK_SIZE;
                uint32_t n = BLOCK_SIZE - off;
                if (n > len) n = len;
                if (dev->read_block(dev, lba, tmp) < 0)
                        return -1;
                for (uint32_t i = 0; i < n; i++)
                        out[i] = tmp[off + i];
                out += n; offset += n; len -= n;
        }
        return 0;
}
