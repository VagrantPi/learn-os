# 教案 — 第 12、13 週|模組 8：驅動框架、VFS 與 FAT 檔案系統

> 學生教材：[`modules/08-drivers-vfs-fat.md`](../modules/08-drivers-vfs-fat.md)
> 參考實作：[`myos/`](https://github.com/VagrantPi/learn-os/tree/main/myos) 的 tag `m08`(`git checkout m08 -- myos && cd myos && make test`)

本模組排兩週：**第 12 週做到「從 ramdisk 讀出檔案」**(block device + FAT32)，**第 13 週做 VFS 包裝，接上模組 7 的系統呼叫**，讓 EL0 程式能開檔讀檔。

## 本模組目標

做完兩週，學生能：

1. 畫出 `應用程式 → syscall → VFS → 檔案系統 → block device → 硬體` 的分層，說出每層的介面。
2. 用 ramdisk 隔離硬體，先把 FAT 邏輯做對(分而治之)。
3. 讀懂 FAT32 的開機磁區、FAT 表、目錄項，並沿叢集鏈讀出跨多個叢集的檔案。
4. 用 `struct file` + `file_ops` 包裝檔案系統，並說出它和模組 2 的 `char_device`、模組 6 的 `proc_ops` 是同一個設計。
5. 新增 `open`、`read` 系統呼叫，讓 EL0 程式讀檔。

## 課前準備(授課者)

- [ ] 確認電腦教室裝好 `dosfstools` 和 `mtools`(macOS：`brew install dosfstools mtools`)。沒裝的話 `make` 會在產生 `fat.img` 時失敗。
- [ ] `git checkout m08 -- myos` 後跑 `make test`，確認 9 項都 PASS。
- [ ] 準備投影用的 hexdump：`xxd -l 512 myos/fat.img`(開機磁區)、`xxd -s $((32*512)) -l 64 myos/fat.img`(FAT 表開頭)。參考映像的版面是 `fat@32 data@158 spc=1 root=2`。
- [ ] 準備「映像放在 .data」的反例：把 Makefile 的 `--rename-section ...` 那一行拿掉，`make clean && make run-icount`。預期現象：`user fault: EC=0x20`。

## 第 12 週：block device + FAT32

### 第 1 節(50 分)：分層與 block device

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–15 | 分層 | 畫出 5 層。提問：「把 SD 卡換成 USB 隨身碟，要改哪幾層？」 |
| 15–30 | `block_device` | 只有 `read_block`/`write_block` 兩個函式指標，以 512 bytes 為單位。和 `char_device`(一次一個字元)對照。 |
| 30–50 | ramdisk | 實作 `rd_read`。說明 `llvm-objcopy -I binary` 產生的 `_binary_fat_img_start/_end` 符號，以及為什麼要 `--rename-section`(呼應模組 7 的 L3 表只涵蓋第一個 2MB)。 |

### 第 2 節(50 分)：看見磁碟上的位元組

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–25 | 開機磁區 | 用 xxd 對照 BPB：offset 11 每磁區 bytes、13 每叢集磁區數、14 保留磁區、16 FAT 數、36 FAT 大小、44 根目錄叢集。全班手算 `fat_start`、`data_start`。 |
| 25–40 | 目錄項 | 找到 `HELLO   TXT` 那 32 bytes，拆出屬性、起始叢集(20–21 高位、26–27 低位)、大小(28–31)。 |
| 40–50 | FAT 表 | 找到 `NUMBERS.TXT` 的起始叢集，在 FAT 表裡一格一格跳，數出它佔幾個叢集(1800 bytes、每叢集 512 bytes → 4 個)。 |

### 第 3 節(50 分)：實作 FAT32 讀檔

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–35 | 實作 | `fat32_mount`、`fat_next`、`to_83`、`walk_root`、`fat32_read`。提醒用 `le16`/`le32`，以及 `attr == 0x0F` 才是長檔名(不是 `& 0x0F`)。 |
| 35–50 | 驗收 | `make run-icount`：`hello.txt` 內容正確；`numbers.txt` 印到 `line 200`，總共 1800 bytes。 |

## 第 13 週：VFS 與系統呼叫

### 第 1 節(50 分)：VFS 包裝

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–15 | 第三次遇到函式指標表 | 並排放 `char_device`、`proc_ops`、`file_ops`。請學生說出共同點。 |
| 15–40 | 實作 | `vfs_open` 建 `struct file`、`fat_file_read` 用 `f->pos` 記錄讀到哪裡。核心這端用 `kcat` 測：每次讀 127 bytes，讀到檔尾。 |
| 40–50 | 作業 8-2 | `fat32_list`(`ls`)：重用 `walk_root`，只是換一個回呼函式。 |

### 第 2 節(50 分)：接上系統呼叫

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–15 | fd 是什麼 | fd 就是 `fd_table` 的索引。為什麼從 3 開始？(0、1、2 是標準輸入、輸出、錯誤。) |
| 15–35 | 實作 | `sys_open`(3 號)、`sys_read`(4 號)；`usys()` 包裝 `svc`，對照 libc 的 `syscall()`。 |
| 35–50 | 驗收 | `make test` 9 項 PASS，其中 `user cat: Hello, ...` 是 EL0 程式透過 open/read/write 印出的。 |

### 第 3 節(50 分)：對映 Linux + 整條路徑回顧

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–20 | 對映 | Elixir：`struct file_operations`、`fs/fat/`、`drivers/block/brd.c`(Linux 的 ramdisk)。 |
| 20–40 | 全路徑 | 從 `user_cat` 的 `svc` 開始，一路追到 `rd_read` 的位元組複製，全班一起寫在黑板上。這是整學期抽象設計的總整理。 |
| 40–50 | 預告模組 9 | 有了檔案和 syscall，下一步是一個能打指令的 shell。 |

## 作業與驗收

| 作業 | 內容 | 評分 rubric(滿分 10) |
|---|---|---|
| 8-1(必做) | ramdisk + FAT 讀檔 | `hello.txt` 內容正確 5 分；跨叢集的檔案完整無誤 3 分；能手算 `data_start` 2 分 |
| 8-2(必做) | `ls` | 列出所有檔案與大小 7 分；正確跳過長檔名、卷標、已刪除項 3 分 |
| 8-3(必做) | VFS + syscall | EL0 程式讀到檔案內容 6 分；`file_ops` 與 `char_device` 的對應說明 4 分 |
| 8-4(挑戰) | 真 SD/EMMC | 加分題：真機讀出 SD 卡檔案，且只改了 block device 那一層 |
| 8-5(挑戰) | 長檔名 / 子目錄 | 加分題：能讀子目錄裡、長檔名的檔案 |

## 常見卡關與助教提示

| 症狀 | 原因 |
|---|---|
| `make` 停在 `mkfs.fat: command not found` | 沒裝 dosfstools / mtools |
| 加了 ramdisk 後 EL0 程式 `EC=0x20` | 映像放在 `.data`，把使用者區推出第一個 2MB |
| BPB 參數是亂數 | offset 抄錯；用 xxd 對照 |
| 檔案只讀到前 512 bytes | 沒呼叫 `fat_next`，或結束判斷寫成 `== 0x0FFFFFFF`(應該 `>= 0x0FFFFFF8`) |
| 內容整個錯位 | `clus_to_lba` 忘了 `- 2` |
| 找不到 `hello.txt` | 沒轉成大寫 8.3 格式，或沒補空白 |
| 有些正常檔案被跳過 | 用 `attr & 0x0F` 判斷長檔名 |
| EL0 讀檔回傳 -1 | `sys_open` 失敗(路徑錯)，或 fd 沒從 3 開始 |

## 參考實作對照

```bash
git checkout m08 -- myos && cd myos
make test          # 9 項 PASS
make run-icount    # 看完整輸出
```

本模組修正的教材問題：

1. 舊版 FAT 程式只有骨架：沒有檔名比對(永遠讀到根目錄第一個檔案)、只讀根目錄第一個磁區、起始叢集高位只取一個 byte、用 `attr & 0x0F` 判斷長檔名(會誤跳過唯讀檔)、沒跳過已刪除項。已改成完整、實測可用的版本。
2. 多 byte 欄位改用 `le16`/`le32` 讀取，不依賴對齊與 strict aliasing。
3. **4MB 映像照預設放進 `.data`，會把模組 7 的使用者區推出第一個 2MB，EL0 程式無法執行**(實測 `EC=0x20`)。改用 `--rename-section` 放到 `.ramdisk`。
4. 補上 macOS 的工具安裝方式，並說明 `mkfs.fat` 對 4MB FAT32 的警告可以忽略。
5. 原文「SD 驅動見第 9 節」指錯位置，改指向作業 8-4。
6. 第 8 節只有 `vfs.h`，補上 `vfs.c`、`sys_open`/`sys_read` 和 EL0 的 `user_cat`。
