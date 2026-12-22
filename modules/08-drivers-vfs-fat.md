# 模組 8 — 驅動框架、VFS 與 FAT 檔案系統

> **本模組地圖**:前面我們有了 CPU、記憶體、多工、保護。現在讓 OS 能**讀寫儲存、認識檔案**。這是本課抽象設計的高潮:我們定義**通用區塊裝置介面**與 **VFS(虛擬檔案系統)**,用 FAT32 當第一個實作,最後從 SD 卡讀出一個真實檔案。你會親眼看到「一套介面、多種實作」如何撐起整個檔案子系統。
>
> 上承:[模組 7 — syscall 與 MMU](./07-syscall-mmu.md)。下接:[模組 9 — 整合 Shell](./09-shell.md)。

---

## 1. 學習目標

做完這個模組,你會:

- 理解**分層驅動模型**:上層不管硬體細節,只透過介面操作。
- 設計 **`struct block_device`**(以區塊為單位讀寫的儲存)。
- 先用 **ramdisk** 實作 block_device(把硬體複雜度隔離),再認識真 SD/EMMC 驅動。
- 設計 **VFS 抽象**(`file`/`inode`/`file_ops`),對映 Linux VFS。
- 實作 **FAT32** 唯讀:解析開機磁區、FAT、目錄項,讀出檔案內容。
- 看清「block_device / VFS」如何一路對映到 Linux 的儲存與檔案子系統。

---

## 2. 先備知識

- [模組 2](./02-uart-kprintf.md):`char_device`(這裡的 `block_device` 是它的兄弟)。
- [模組 3](./03-memory.md):`kmalloc`(緩衝區)、`list.h`。
- 對「位元組、磁區、位移」的計算要細心(FAT 全是這些)。

---

## 3. 核心概念一:分層驅動模型

「讀一個檔案」牽涉好幾層,每層只做自己的事、透過介面往下呼叫:

```
   應用/Shell:  open("/hello.txt")  read(...)
        │            透過 VFS 介面
        ▼
   VFS 層:      不管是 FAT 還是 ext,只呼叫 file_ops
        │            FAT32 實作 file_ops
        ▼
   FAT32 層:    「檔案在哪些磁區」→ 換算成 block 讀取
        │            透過 block_device 介面
        ▼
   區塊裝置層:  block_device->read_block(dev, lba, buf)
        │            SD/EMMC 或 ramdisk 實作
        ▼
   硬體:        SD 卡控制器 / 記憶體
```

**這樣分層的威力**:換掉最底層(SD → USB 隨身碟),上面 FAT/VFS 完全不用改;換掉檔案系統(FAT → ext2),上面應用完全不用改。**每一層都是一個「介面」,實作可抽換。** 這正是 Linux 儲存子系統的架構。

---

## 4. 動手做(一):`block_device` 介面

`include/block_device.h`:
```c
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
```

`kernel/block.c`:
```c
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
```

---

## 5. 動手做(二):先用 ramdisk 實作(隔離硬體複雜度)

真 SD/EMMC 驅動很複雜(EMMC 控制器、時脈、命令序列)。**教學策略:先把一個 FAT 映像檔嵌進核心當「記憶體磁碟」,讓上層 FAT/VFS 先跑通,再回頭換成真 SD。** 這樣一次只對付一個難題。

`drivers/ramdisk.c`:
```c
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
```

### 製作 fat.img 並嵌進核心

需要兩個工具:`mkfs.fat`(dosfstools)和 `mcopy`(mtools,免 root 就能把檔案放進映像)。macOS:`brew install dosfstools mtools`;Ubuntu:`sudo apt install dosfstools mtools`。

想放進磁碟的檔案都放在 `myos/disk/`(參考實作放了 `hello.txt` 和 1800 bytes 的 `numbers.txt`,後者跨好幾個叢集,用來驗證 FAT 鏈結)。Makefile 加上:
```makefile
# ── 模組 8:ramdisk 用的 FAT32 映像(需要 dosfstools + mtools)──
DISK_FILES := $(wildcard disk/*)
fat.img: $(DISK_FILES)
	rm -f $@
	dd if=/dev/zero of=$@ bs=1M count=4 2>/dev/null
	mkfs.fat -F 32 $@ >/dev/null 2>&1   # 4MB 對 FAT32 偏小,mkfs.fat 會警告,教學用無妨
	mcopy -i $@ $(DISK_FILES) ::/

# 把 fat.img 變成可連結的 .o(符號 _binary_fat_img_start/_end),資料放到 .ramdisk section
fat_img.o: fat.img
	$(OBJCOPY) -I binary -O elf64-littleaarch64 -B aarch64 \
		--rename-section .data=.ramdisk,alloc,load,readonly,data,contents $< $@

```
並把 `fat_img.o` 加進 `OBJS`、`fat.img` 加進 `clean`。

> `mkfs.fat` 會警告 `Number of clusters for 32 bit FAT is less then suggested minimum`:FAT32 規格建議至少 65525 個叢集,4MB 不夠。映像照樣能用,教學上不影響。

> **為什麼要 `--rename-section`?** `llvm-objcopy -I binary` 預設把資料放進 `.data`。4MB 的映像塞進 `.data` 後,排在後面的使用者區(模組 7)會被推到 4MB 之外,離開第一個 2MB 的 L3 表,EL0 程式就不能執行了(實測 `user fault: EC=0x20`)。所以把它改名成 `.ramdisk`,在 `linker.ld` 的 `.bss` 之後另外放:
> ```
>         /* 模組 8:嵌進核心的 FAT 映像(ramdisk)。放在使用者區之後,才不會把使用者區推出第一個 2MB */
>         . = ALIGN(4096);
>         .ramdisk : { *(.ramdisk) }
> ```

> **這一步的教學價值**:先隔離,讓學生在「已知資料正確」的 ramdisk 上除錯 FAT 邏輯;等 FAT 通了,SD 驅動壞了也知道問題在硬體那層。**分而治之**是系統開發的核心方法論。

真 SD/EMMC 驅動見作業 8-4(它一樣只是實作 `block_device`,上層零改動)。

---

## 6. 核心概念二:FAT32 檔案系統

FAT32 是最簡單、最適合教學的檔案系統。磁碟被分成三部分:

```
 ┌──────────────┐ LBA 0
 │ 開機磁區      │  記錄:每磁區大小、每叢集幾磁區、FAT 位置、根目錄叢集號
 ├──────────────┤
 │ FAT 表        │  一張「叢集鏈結表」:檔案的下一個叢集是誰
 ├──────────────┤
 │ 資料區        │  以「叢集(cluster)」為單位存放檔案內容與目錄
 └──────────────┘
```

- **叢集(cluster)**:配置的最小單位(如 8 個磁區 = 4KB)。
- **FAT 是一個陣列**:`FAT[N]` 告訴你「叢集 N 之後接哪個叢集」,`0x0FFFFFFF` 代表結束。檔案內容散在多個叢集,靠 FAT 串起來 —— **本質就是模組 3 的鏈結串列,只是存在磁碟上**。
- **目錄也是檔案**:目錄的內容是一連串 32-byte 的「目錄項」,每項記一個檔名、屬性、起始叢集、大小。

### 讀一個檔案的步驟
1. 讀 LBA 0 開機磁區,取得版面參數(FAT 起點、資料區起點、根目錄叢集)。
2. 讀根目錄叢集,逐個 32-byte 目錄項比對檔名,找到目標,拿到它的起始叢集與大小。
3. 從起始叢集開始,反覆「讀這個叢集的資料 → 查 FAT 找下一個叢集」,直到 FAT 給出結束標記。

---

## 7. 動手做(三):FAT32 唯讀

`include/fat32.h`:
```c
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
```

`fs/fat32.c`:
```c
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
```

幾個容易寫錯的地方(舊版教材的骨架都踩到了):

| 細節 | 錯誤寫法 | 正確做法 |
|---|---|---|
| 讀多 byte 欄位 | `*(uint32_t *)(sec + 36)` | 用 `le16`/`le32` 一個 byte 一個 byte 組:不依賴位址對齊,也不受編譯器 strict aliasing 影響 |
| 跳過特殊目錄項 | `if (e[11] & 0x0F) continue;` | 長檔名項是 `attr == 0x0F`;`& 0x0F` 會連「唯讀/隱藏/系統」屬性的正常檔案一起跳過 |
| 已刪除的檔案 | 沒處理 | 第一個 byte 是 `0xE5` 就跳過 |
| 起始叢集 | `(e[20] << 16) \| ...` | 高 16 位是 `e[20..21]` 兩個 byte,只取 `e[20]` 在大磁碟上會錯 |
| 根目錄 | 只讀第一個磁區(16 項) | 根目錄本身也是一條叢集鏈,要沿 FAT 走 |
| 檔名比對 | 沒做 | 把 `hello.txt` 轉成 8.3 格式 `HELLO   TXT` 再逐 byte 比 |

**重點是看見那條 `while (clus < FAT_EOC) { 讀; clus = fat_next(clus); }` —— 它就是在走一條存在磁碟上的鏈結串列。**

---

## 8. 動手做(四):VFS 包裝

最後把 FAT 藏在通用的 VFS 介面後面,讓上層用統一的 `open/read`。

`include/vfs.h`:
```c
#ifndef _VFS_H
#define _VFS_H
#include "types.h"

struct file;
/* 對映 Linux 的 struct file_operations */
struct file_ops {
        int  (*read)(struct file *f, void *buf, size_t len);
        int  (*write)(struct file *f, const void *buf, size_t len);
        void (*close)(struct file *f);
};
struct file {
        struct file_ops *ops;
        uint64_t pos;
        void *priv;
};

struct file *vfs_open(const char *path);
int  vfs_read(struct file *f, void *buf, size_t len);
void vfs_close(struct file *f);
#endif
```

`fs/vfs.c`:`vfs_open` 呼叫 FAT 找檔案、建一個 `struct file`(ops 指向 FAT 的實作):
```c
#include "vfs.h"
#include "fat32.h"
#include "memory.h"

/* FAT 版的 file_ops:priv 指向這個檔案在 FAT 上的位置 */
struct fat_file {
        uint32_t start, size;
};

static int fat_file_read(struct file *f, void *buf, size_t len)
{
        struct fat_file *ff = f->priv;
        int n = fat32_read(ff->start, ff->size, f->pos, buf, len);
        if (n > 0)
                f->pos += n;                   /* 讀完往後移,下次接著讀 */
        return n;
}

static void fat_file_close(struct file *f)
{
        kfree(f->priv);
        kfree(f);
}

static struct file_ops fat_file_ops = {
        .read  = fat_file_read,
        .write = NULL,                         /* 唯讀檔案系統 */
        .close = fat_file_close,
};

struct file *vfs_open(const char *path)
{
        uint32_t start, size;
        if (fat32_lookup(path, &start, &size) < 0)
                return NULL;

        struct file *f = kmalloc(sizeof(*f));
        struct fat_file *ff = kmalloc(sizeof(*ff));
        if (!f || !ff)
                return NULL;
        ff->start = start;
        ff->size  = size;
        f->ops  = &fat_file_ops;
        f->pos  = 0;
        f->priv = ff;
        return f;
}

int vfs_read(struct file *f, void *buf, size_t len)
{
        return f->ops->read ? f->ops->read(f, buf, len) : -1;
}

void vfs_close(struct file *f)
{
        if (f->ops->close)
                f->ops->close(f);
}
```

**注意這個 `file_ops` 和模組 2 的 `char_device`、模組 6 看到的 Linux `proc_ops` 是同一個設計 —— 一組函式指標。** 你已經第三次遇到同一個模式了,這不是巧合,這就是 kernel 的世界觀。

### 接上系統呼叫(作業 8-3)

`kernel/syscall.c` 加上 `open`(3 號)與 `read`(4 號):
```c
/* 模組 8:開檔、讀檔。fd 0~2 保留給標準輸入/輸出/錯誤,檔案從 3 開始 */
#define NR_FDS 8
static struct file *fd_table[NR_FDS];  /* 教學簡化:全系統共用一張表(Linux 是每個行程一張) */

static long sys_open(long path, long a1, long a2)
{
        (void)a1; (void)a2;
        struct file *f = vfs_open((const char *)path);
        if (!f)
                return -1;
        for (int fd = 3; fd < NR_FDS; fd++) {
                if (!fd_table[fd]) {
                        fd_table[fd] = f;
                        return fd;
                }
        }
        vfs_close(f);                  /* fd 用完了 */
        return -1;
}

static long sys_read(long fd, long buf, long len)
{
        if (fd < 3 || fd >= NR_FDS || !fd_table[fd])
                return -1;
        return vfs_read(fd_table[fd], (void *)buf, len);
}

#define NR_SYSCALLS 8
static syscall_fn syscall_table[NR_SYSCALLS] = {
        [1] = sys_write,
        [2] = sys_exit,
        [3] = sys_open,
        [4] = sys_read,
};

```

`kernel/user.c` 加一個使用者程式。一直手寫 `svc` 很累,先包成 `usys()`(就是 libc 的 `syscall()`);`user_stack` 改成 3 份、`user_progs` 加上 `user_cat`:
```c
/* 模組 8:把 svc 包成函式(就像 libc 的 syscall()),always_inline 確保它直接展開在使用者程式裡 */
static inline __attribute__((always_inline))
long usys(long nr, long a0, long a1, long a2)
{
        register long x8 asm("x8") = nr;
        register long x0 asm("x0") = a0;
        register long x1 asm("x1") = a1;
        register long x2 asm("x2") = a2;
        asm volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2) : "memory");
        return x0;                             /* 回傳值在 x0 */
}

static const char cat_path[] __user_rodata = "/hello.txt";
static const char cat_tag[]  __user_rodata = "user cat: ";
static char cat_buf[64] __attribute__((section(".user.data")));

/* 使用者程式三(模組 8):open → read → write,像一個迷你 cat */
static void __user_text user_cat(void)
{
        long fd = usys(3, (long)cat_path, 0, 0);          /* open */
        long n = usys(4, fd, (long)cat_buf, sizeof(cat_buf));  /* read */
        usys(1, 1, (long)cat_tag, sizeof(cat_tag) - 1);
        usys(1, 1, (long)cat_buf, n);                     /* write 到螢幕 */
        usys(2, 0, 0, 0);                                 /* exit(0) */
}

```

`kernel/kmain.c`(本模組的測試):
```c
#include "types.h"
#include "char_device.h"
#include "kprintf.h"
#include "memory.h"
#include "irq.h"
#include "task.h"
#include "block_device.h"
#include "fat32.h"
#include "vfs.h"

struct char_device *uart_pl011_init(void);
void timer_init(unsigned int hz);
void mmu_init(void);
void start_user(void *arg);          /* kernel/user.c:降到 EL0 跑第 arg 個使用者程式 */
struct block_device *ramdisk_init(void);

/* 用 VFS 讀出整個檔案並印出(核心這端的 cat) */
static void kcat(const char *path)
{
        char buf[128];
        int n, total = 0;
        struct file *f = vfs_open(path);
        if (!f) {
                kprintf("%s: not found\n", path);
                return;
        }
        while ((n = vfs_read(f, buf, sizeof(buf) - 1)) > 0) {   /* 每次讀一段,f->pos 自動往後 */
                buf[n] = '\0';
                kprintf("%s", buf);
                total += n;
        }
        vfs_close(f);
        kprintf("(%d bytes)\n", total);
}

void kmain(void)
{
        struct char_device *uart = uart_pl011_init();
        console_set(uart);
        mem_init();

        mmu_init();
        uint64_t sctlr;
        asm volatile("mrs %0, sctlr_el1" : "=r"(sctlr));
        kprintf("mmu: enabled (SCTLR_EL1.M=%lu)\n", sctlr & 1);   /* 能印出來 = UART(device)映射正確 */

        if (fat32_mount(ramdisk_init()) < 0)
                kprintf("mount failed\n");
        kprintf("ls /:\n");
        fat32_list();
        kprintf("reading /hello.txt ...\n--- file content ---\n");
        kcat("/hello.txt");
        kprintf("--------------------\n");
        kcat("/numbers.txt");                 /* 1800 bytes:跨好幾個叢集,驗證沿 FAT 鏈結讀取 */

        sched_init();
        task_create(start_user, (void *)2);   /* user_cat:EL0 用 open/read/write 讀檔 */

        timer_init(100);                      /* tick 有在跑 = 0x40000000 本地中斷控制器映射正確 */
        local_irq_enable();
        while (1)
                asm volatile("wfi");
}
```

Makefile 的 `SRCS_C` 加上 `kernel/block.c drivers/ramdisk.c fs/fat32.c fs/vfs.c`。

---

## 9. 驗收里程碑

`make run-icount`(或 `make test`)後,核心掛載檔案系統、列出檔案、讀出內容,EL0 程式也透過 syscall 讀到同一個檔案:
```
fat32: fat@32 data@158 spc=1 root=2
ls /:
  HELLO.TXT  40 bytes
  NUMBERS.TXT  1800 bytes
reading /hello.txt ...
--- file content ---
Hello, this file lives on a FAT32 disk!
(40 bytes)
--------------------
line 001
...
line 200
(1800 bytes)
timer: cntfrq=62500000, interval=625000 (100 Hz)
user cat: Hello, this file lives on a FAT32 disk!
user exited with code 0
```
**成功條件:印出的內容 == 你放進 fat.img 的檔案內容。** 參考實作實測 `numbers.txt` 的 200 行和原檔完全一致(它佔 4 個叢集,證明 FAT 鏈結走對了)。你的 OS 現在懂儲存、懂檔案了。

---

## 10. 常見坑與除錯

| 症狀 | 原因 | 解法 |
|---|---|---|
| BPB 參數是亂數 | 讀錯 offset,或 struct 沒 packed | 逐欄位對 FAT 規格 offset;用 `packed` |
| 檔案內容前對後錯 | 叢集轉 LBA 公式錯(忘了 -2) | `clus_to_lba = data_start + (clus-2)*spc` |
| 讀到一半停 | FAT 鏈結判斷結束值錯 | 結束值 `>= 0x0FFFFFF8` |
| 找不到檔案 | 8.3 檔名比對沒處理空白填充 | 8.3 名不足補空白(0x20) |
| ramdisk 讀到全 0 | `_binary_..._start` 符號名不對 | 用 `nm fat_img.o` 查實際符號名 |
| 換成真 SD 後全錯 | EMMC 初始化順序/時脈 | 先確認 ramdisk 版全對,再單獨除錯 SD |
| 加了 ramdisk 後 EL0 程式 `EC=0x20` | 4MB 映像放在 `.data`,把使用者區推出第一個 2MB | objcopy `--rename-section .data=.ramdisk`,放到 `.bss` 之後 |
| `make` 說找不到 `mkfs.fat` / `mcopy` | 沒裝 dosfstools / mtools | `brew install dosfstools mtools` |
| 正常檔案卻找不到 | 用 `attr & 0x0F` 跳過長檔名,連唯讀檔也跳過 | 用 `attr == 0x0F` 判斷長檔名 |

> **除錯技巧**:寫一個 `hexdump(buf, n)` 印出磁區的十六進位內容,對照真實 fat.img(`xxd fat.img | less`)。**能看見磁碟上的位元組**,FAT 就不再神秘。

---

## 11. 通用接口設計與對映 Linux

| 你的設計 | Linux 對應 |
|---|---|
| `struct block_device` | **同名** `struct block_device` / `block_device_operations` |
| `struct file_ops` | **同名** `struct file_operations` |
| `struct file` / `vfs_open` | **同名** `struct file` / VFS `do_sys_open` |
| FAT32 實作 file_ops | `fs/fat/`(Linux 真的有 FAT 驅動) |
| ramdisk | `drivers/block/brd.c`(Linux 的 ramdisk!) |

**去看看**:Bootlin Elixir 搜 `struct file_operations`(你模組 2 就見過)、`fs/fat/`、`drivers/block/brd.c`。你會發現你這學期做的每一層,Linux 都有對應的真實子系統,連 ramdisk 都有。**模組 7 的 `sys_write` 之後接的,正是這裡的 VFS** —— 現在整條 `write() → VFS → 檔案系統 → block device → 硬體` 你都親手走過了。

---

## 12. 作業

### 作業 8-1(必做):ramdisk + FAT 讀檔
用 ramdisk 掛 FAT32,讀出 `hello.txt`,通過第 9 節里程碑。
**驗收**:內容正確。

### 作業 8-2(必做):`ls`
實作走訪根目錄、印出所有檔名與大小的 `fat32_list()`。
**驗收**:列出 fat.img 裡所有檔案,大小正確。

### 作業 8-3(必做):VFS 包裝 + 接上 syscall
用 `vfs_open/read` 包 FAT,並新增 `sys_open`/`sys_read` 系統呼叫(接模組 7),讓 EL0 程式能開檔讀檔。
**驗收**:EL0 程式 `open("/hello.txt")` 讀到內容。

### 作業 8-4(挑戰):真 SD/EMMC 驅動
把 ramdisk 換成真 SD 卡驅動(實作同一個 `block_device`),在真機讀出卡上的檔案。上層一行不改。
**驗收**:真機讀出 SD 卡上的檔案;寫下「我只改了哪一層」。

### 作業 8-5(挑戰):長檔名 / 子目錄
支援 VFAT 長檔名與 `/dir/file.txt` 的路徑解析。
**驗收**:能讀子目錄中、長檔名的檔案。

---

## 13. 本模組檢查清單

- [ ] 理解分層驅動模型:每層是介面、實作可抽換
- [ ] 設計 `block_device` 並用 ramdisk 實作
- [ ] 理解 FAT32 三大區與「FAT = 磁碟上的鏈結串列」
- [ ] FAT32 唯讀:能讀出檔案內容
- [ ] 用 VFS 包裝,體會與 `char_device`/`proc_ops` 同一個模式
- [ ] 看過 Linux 的 `file_operations`、`fs/fat`、`brd.c`
- [ ] 完成作業 8-2(ls)、8-3(VFS + syscall)

做完以上,前往 **[模組 9 — 整合 Shell](./09-shell.md)**。我們把 UART、記憶體、task、VFS 全部串起來,做一個能敲指令的互動式 shell —— 你的小 OS 終於變成「一個能用的作業系統」。
