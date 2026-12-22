#ifndef _FAT32_H
#define _FAT32_H
#include "types.h"
#include "block_device.h"

int  fat32_mount(struct block_device *dev);
/* 在根目錄找檔案,成功回傳 0 並填入起始叢集與大小 */
int  fat32_lookup(const char *name, uint32_t *start, uint32_t *size);
/* 從檔案的第 pos 個 byte 開始讀最多 len bytes,回傳實際讀到的數量 */
int  fat32_read(uint32_t start, uint32_t size, uint32_t pos, void *buf, size_t len);
void fat32_list(void);

#endif
