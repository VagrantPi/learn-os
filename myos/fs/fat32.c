#include "fat32.h"
#include "kprintf.h"

static struct block_device *bdev;
static uint32_t fat_start, data_start, sec_per_clus, root_clus;

#define FAT_EOC   0x0FFFFFF8         /* >= 這個值代表叢集鏈結束 */
#define ATTR_LFN  0x0F               /* 長檔名項 */
#define ATTR_VOL  0x08               /* 卷標 */
#define ATTR_DIR  0x10               /* 子目錄 */

/* 磁碟上是 little-endian,一個 byte 一個 byte 組起來,不怕位址沒對齊 */
static uint16_t le16(const uint8_t *p) { return p[0] | (p[1] << 8); }
static uint32_t le32(const uint8_t *p) { return le16(p) | ((uint32_t)le16(p + 2) << 16); }

static uint32_t clus_to_lba(uint32_t clus)
{
        return data_start + (clus - 2) * sec_per_clus;
}

int fat32_mount(struct block_device *dev)
{
        uint8_t sec[BLOCK_SIZE];

        bdev = dev;
        if (dev->read_block(dev, 0, sec) < 0)
                return -1;
        if (sec[510] != 0x55 || sec[511] != 0xAA || le16(sec + 11) != BLOCK_SIZE) {
                kprintf("fat32: not a FAT volume\n");
                return -1;
        }
        /* BPB(BIOS Parameter Block)欄位的固定 offset,見 FAT 規格 */
        uint16_t rsvd = le16(sec + 14);
        uint8_t  nfat = sec[16];
        uint32_t fsz  = le32(sec + 36);
        sec_per_clus  = sec[13];
        root_clus     = le32(sec + 44);
        fat_start  = rsvd;
        data_start = rsvd + nfat * fsz;
        kprintf("fat32: fat@%u data@%u spc=%u root=%u\n",
                fat_start, data_start, sec_per_clus, root_clus);
        return 0;
}

/* 查 FAT:給叢集號,回傳下一個叢集號 */
static uint32_t fat_next(uint32_t clus)
{
        uint8_t sec[BLOCK_SIZE];
        uint32_t fat_offset = clus * 4;
        uint32_t lba = fat_start + fat_offset / BLOCK_SIZE;
        if (bdev->read_block(bdev, lba, sec) < 0)
                return FAT_EOC;
        return le32(sec + fat_offset % BLOCK_SIZE) & 0x0FFFFFFF;
}

/* "hello.txt" → "HELLO   TXT"(8.3 格式:主檔名 8 字、副檔名 3 字,不足補空白,全大寫) */
static void to_83(const char *name, char out[11])
{
        int i = 0;
        for (int k = 0; k < 11; k++)
                out[k] = ' ';
        if (*name == '/')
                name++;
        while (*name && *name != '.' && i < 8) {
                char c = *name++;
                out[i++] = (c >= 'a' && c <= 'z') ? c - 32 : c;
        }
        while (*name && *name != '.')
                name++;                        /* 主檔名超過 8 字:截掉 */
        if (*name == '.')
                name++;
        for (i = 8; *name && i < 11; i++) {
                char c = *name++;
                out[i] = (c >= 'a' && c <= 'z') ? c - 32 : c;
        }
}

/* 走訪根目錄的每個「正常」目錄項;fn 回傳非 0 就停止 */
static int walk_root(int (*fn)(const uint8_t *e, void *arg), void *arg)
{
        uint8_t sec[BLOCK_SIZE];
        uint32_t clus = root_clus;

        while (clus >= 2 && clus < FAT_EOC) {          /* 根目錄本身也是一條叢集鏈 */
                for (uint32_t s = 0; s < sec_per_clus; s++) {
                        if (bdev->read_block(bdev, clus_to_lba(clus) + s, sec) < 0)
                                return -1;
                        for (int i = 0; i < BLOCK_SIZE; i += 32) {
                                const uint8_t *e = sec + i;
                                if (e[0] == 0x00)
                                        return 0;      /* 0x00:之後都沒有目錄項了 */
                                if (e[0] == 0xE5)
                                        continue;      /* 0xE5:已刪除的檔案 */
                                if (e[11] == ATTR_LFN || (e[11] & ATTR_VOL))
                                        continue;      /* 長檔名項、卷標 */
                                if (fn(e, arg))
                                        return 1;
                        }
                }
                clus = fat_next(clus);
        }
        return 0;
}

struct lookup_arg {
        char name83[11];
        uint32_t start, size;
};

static int match(const uint8_t *e, void *arg)
{
        struct lookup_arg *a = arg;
        for (int k = 0; k < 11; k++)
                if (e[k] != (uint8_t)a->name83[k])
                        return 0;
        a->start = ((uint32_t)le16(e + 20) << 16) | le16(e + 26);  /* 起始叢集:高 16 位 + 低 16 位 */
        a->size  = le32(e + 28);
        return 1;
}

int fat32_lookup(const char *name, uint32_t *start, uint32_t *size)
{
        struct lookup_arg a;
        to_83(name, a.name83);
        if (walk_root(match, &a) != 1)
                return -1;
        *start = a.start;
        *size  = a.size;
        return 0;
}

int fat32_read(uint32_t start, uint32_t size, uint32_t pos, void *buf, size_t len)
{
        uint8_t sec[BLOCK_SIZE];
        uint32_t clus_bytes = sec_per_clus * BLOCK_SIZE;
        uint32_t clus = start;
        uint8_t *out = buf;
        size_t got = 0;

        if (pos >= size)
                return 0;
        if (len > size - pos)
                len = size - pos;

        /* 先沿鏈結跳過 pos 之前的叢集 */
        for (uint32_t skip = pos / clus_bytes; skip && clus < FAT_EOC; skip--)
                clus = fat_next(clus);
        pos %= clus_bytes;

        /* 這就是在走一條「存在磁碟上的鏈結串列」 */
        while (got < len && clus >= 2 && clus < FAT_EOC) {
                for (uint32_t s = pos / BLOCK_SIZE; s < sec_per_clus && got < len; s++) {
                        if (bdev->read_block(bdev, clus_to_lba(clus) + s, sec) < 0)
                                return -1;
                        for (uint32_t b = pos % BLOCK_SIZE; b < BLOCK_SIZE && got < len; b++)
                                out[got++] = sec[b];
                        pos = 0;               /* 只有第一個磁區要從中間開始讀 */
                }
                clus = fat_next(clus);
        }
        return got;
}

static int print_entry(const uint8_t *e, void *arg)
{
        (void)arg;
        char name[13];
        int n = 0;
        for (int k = 0; k < 8 && e[k] != ' '; k++)
                name[n++] = e[k];
        if (e[8] != ' ') {
                name[n++] = '.';
                for (int k = 8; k < 11 && e[k] != ' '; k++)
                        name[n++] = e[k];
        }
        name[n] = '\0';
        kprintf("  %s%s  %u bytes\n", name, (e[11] & ATTR_DIR) ? "/" : "", le32(e + 28));
        return 0;
}

void fat32_list(void)
{
        walk_root(print_entry, NULL);
}
