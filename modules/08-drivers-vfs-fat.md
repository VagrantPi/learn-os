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

```c
/* ramdisk:一塊記憶體當磁碟。fat.img 用 objcopy 嵌進核心 */
extern uint8_t _binary_fat_img_start[];   /* 由連結器提供 */

static int rd_read(struct block_device *dev, uint64_t lba, void *buf)
{
        (void)dev;
        uint8_t *src = _binary_fat_img_start + lba * BLOCK_SIZE;
        for (int i = 0; i < BLOCK_SIZE; i++)
                ((uint8_t *)buf)[i] = src[i];
        return 0;
}
static struct block_device ramdisk = { .read_block = rd_read };
```

製作 fat.img 與嵌入(在你的建置流程):
```bash
# 造一個 4MB FAT32 映像,放一個檔案進去
dd if=/dev/zero of=fat.img bs=1M count=4
mkfs.fat -F 32 fat.img
# (mount 或用 mtools 放入 hello.txt;mtools 免 root)
mcopy -i fat.img hello.txt ::/hello.txt

# 把 fat.img 變成可連結的 .o,提供 _binary_fat_img_start 符號
llvm-objcopy -I binary -O elf64-littleaarch64 -B aarch64 fat.img fat_img.o
```

> **這一步的教學價值**:先隔離,讓學生在「已知資料正確」的 ramdisk 上除錯 FAT 邏輯;等 FAT 通了,SD 驅動壞了也知道問題在硬體那層。**分而治之**是系統開發的核心方法論。

真 SD/EMMC 驅動的實作,見第 9 節「延伸」與參考碼(它一樣只是實作 `block_device`,上層零改動)。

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

`fs/fat32.c`(核心邏輯節錄):
```c
#include "block_device.h"
#include "kprintf.h"

struct fat_bpb {                    /* 開機磁區關鍵欄位(用 packed 對齊) */
        uint16_t bytes_per_sec;
        uint8_t  sec_per_clus;
        uint16_t rsvd_sec;
        uint8_t  num_fats;
        uint32_t fat_size32;
        uint32_t root_clus;
} __attribute__((packed));

static struct block_device *bdev;
static uint32_t fat_start, data_start, sec_per_clus, root_clus;

static uint32_t clus_to_lba(uint32_t clus)
{
        return data_start + (clus - 2) * sec_per_clus;
}

void fat32_mount(struct block_device *dev)
{
        bdev = dev;
        uint8_t sec[BLOCK_SIZE];
        dev->read_block(dev, 0, sec);
        /* 依 FAT 規格的固定 offset 讀出參數(此處示意) */
        uint16_t rsvd = *(uint16_t *)(sec + 14);
        uint8_t  nfat = sec[16];
        uint32_t fsz  = *(uint32_t *)(sec + 36);
        sec_per_clus  = sec[13];
        root_clus     = *(uint32_t *)(sec + 44);
        fat_start  = rsvd;
        data_start = rsvd + nfat * fsz;
        kprintf("fat32: fat@%u data@%u spc=%u root=%u\n",
                fat_start, data_start, sec_per_clus, root_clus);
}

/* 查 FAT:給叢集號,回傳下一個叢集號 */
static uint32_t fat_next(uint32_t clus)
{
        uint8_t sec[BLOCK_SIZE];
        uint32_t fat_offset = clus * 4;
        uint32_t lba = fat_start + fat_offset / BLOCK_SIZE;
        bdev->read_block(bdev, lba, sec);
        uint32_t val = *(uint32_t *)(sec + fat_offset % BLOCK_SIZE);
        return val & 0x0FFFFFFF;
}

/* 在根目錄找檔名,讀出內容到 buf,回傳位元組數 */
int fat32_read_file(const char *name, void *buf, size_t max)
{
        uint8_t sec[BLOCK_SIZE];
        uint32_t lba = clus_to_lba(root_clus);
        bdev->read_block(bdev, lba, sec);
        for (int i = 0; i < BLOCK_SIZE; i += 32) {
                uint8_t *e = sec + i;
                if (e[0] == 0x00) break;         /* 目錄結束 */
                if (e[11] & 0x0F) continue;      /* 跳過長檔名/卷標項 */
                /* e[0..10] 是 8.3 檔名;此處簡化比對(作業補完整) */
                uint32_t start = (e[20] << 16) | e[26] | (e[27] << 8);
                uint32_t size  = *(uint32_t *)(e + 28);
                /* ...比對 name 是否等於這個目錄項的 8.3 名... */
                /* 命中後,沿叢集鏈讀出 size bytes */
                uint32_t clus = start, got = 0;
                while (clus < 0x0FFFFFF8 && got < size && got < max) {
                        uint32_t clba = clus_to_lba(clus);
                        for (uint32_t s = 0; s < sec_per_clus; s++) {
                                bdev->read_block(bdev, clba + s, sec);
                                for (int b = 0; b < BLOCK_SIZE && got < size && got < max; b++)
                                        ((uint8_t *)buf)[got++] = sec[b];
                        }
                        clus = fat_next(clus);
                }
                return got;
        }
        return -1;
}
```

> FAT 有很多細節(8.3 檔名格式、長檔名、大小端)。這裡給骨架,作業請你把「檔名比對」與「長檔名」補完整。**重點是看見那條 `while (clus...) { 讀; clus = fat_next(clus); }` —— 它就是在走一條存在磁碟上的鏈結串列。**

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

`vfs_open` 內部呼叫 FAT 找檔案、建一個 `struct file`(ops 指向 FAT 的實作)。**注意這個 `file_ops` 和模組 2 的 `char_device`、模組 6 看到的 Linux `proc_ops` 是同一個設計 —— 一組函式指標。** 你已經第三次遇到同一個模式了,這不是巧合,這就是 kernel 的世界觀。

---

## 9. 驗收里程碑

`make run` 後,核心掛載檔案系統、從卡上讀出 `hello.txt` 並印出內容:
```
fat32: fat@... data@... spc=... root=...
reading /hello.txt ...
--- file content ---
Hello, this file lives on a FAT32 disk!
--------------------
```
**成功條件:印出的內容 == 你放進 fat.img 的檔案內容。** 你的 OS 現在懂儲存、懂檔案了。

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
