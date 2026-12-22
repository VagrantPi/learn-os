# 共同約定 (CONVENTIONS)

> 這份文件是**所有模組共用的地基**。專案骨架、命名、程式風格、工具鏈指令、通用接口都定義在這裡。
> 每個模組的程式碼都沿用這裡的約定,後面的模組會直接引用前面模組寫好的檔案。

---

## 1. 目標平台參數

| 項目 | 值 | 備註 |
|---|---|---|
| 架構 | AArch64 (ARMv8-A) | 64-bit |
| 主要開發平台 | QEMU `-M raspi3b` | 迭代快、可接 GDB |
| 真機目標 | Raspberry Pi 3B/3B+ | 4B 亦可,週邊基底位址不同 |
| Kernel 載入位址 | `0x80000` | AArch64 開機約定 |
| 週邊基底 (peripheral base) | RPi3 = `0x3F000000`<br>RPi4 = `0xFE000000`<br>QEMU raspi3b = `0x3F000000` | 用巨集 `PBASE` 統一 |
| 開機映像檔名 | `kernel8.img` | `8` 代表 AArch64;RPi 韌體看檔名決定進入 64-bit |

> **為什麼是 `kernel8.img`**:Raspberry Pi 的 GPU 韌體(`bootcode.bin`/`start.elf`)看到 SD 卡根目錄有 `kernel8.img` 就會以 64-bit 模式把它載到 `0x80000` 並跳過去。這是我們整個 OS 的進入點。

---

## 2. 開發環境與工具鏈

### 需要安裝的東西

```bash
# macOS (Homebrew) — 已實測可用的組合(LLVM 路線)
brew install qemu          # qemu-system-aarch64
brew install lld           # ld.lld(Xcode 附的 clang 能編 AArch64,但沒有 lld)
brew install llvm          # llvm-objcopy / llvm-objdump / llvm-readelf / llvm-nm
# llvm 是 keg-only,工具在 $(brew --prefix llvm)/bin,建議加進 PATH:
#   echo 'export PATH="$(brew --prefix llvm)/bin:$PATH"' >> ~/.zshrc

# Ubuntu / WSL
sudo apt install qemu-system-arm clang lld llvm gdb-multiarch

# 除錯器:Linux 用 gdb-multiarch;macOS 用系統內建 lldb(見模組 0 第 9 節)
```

> **已驗證環境**:`examples/` 與 `myos/` 中已完成的程式碼(進度見 [`PROGRESS.md`](./PROGRESS.md))都以 macOS + Apple clang 16 / Homebrew clang 23 + lld 23 + QEMU 11 實際編譯並在 `-M raspi3b` 跑過。

> **工具鏈兩條路線**,課程以何者為主由授課者決定,指令等價:
> - **GCC 路線**:`aarch64-none-elf-gcc` / `aarch64-none-elf-ld` / `aarch64-none-elf-objcopy`
> - **LLVM 路線**(macOS 較好裝):`clang --target=aarch64-elf` / `ld.lld` / `llvm-objcopy`
>
> 本教材程式碼兩者皆可編,Makefile 會用變數切換。

### 核心指令備忘(細節在各模組展開)

```bash
# 編譯 + 連結 → ELF
# 把 ELF 轉成純二進位映像
llvm-objcopy -O binary kernel8.elf kernel8.img

# QEMU 執行(序列埠導到 terminal,-display none 不開圖形視窗)
qemu-system-aarch64 -M raspi3b -display none -serial stdio -kernel kernel8.elf

# QEMU + 等待 GDB 連入(-S 停在第一條指令,-s 開 1234 埠)
qemu-system-aarch64 -M raspi3b -display none -serial stdio -kernel kernel8.elf -S -s
# 另一個終端:
#   gdb-multiarch kernel8.elf -ex 'target remote :1234'     (Linux)
#   lldb kernel8.elf -o 'gdb-remote 1234'                   (macOS)
```

> QEMU 可直接吃 `.elf`(方便帶除錯符號);燒真機才需要 `.img`。

---

## 3. 專案骨架(整學期共用同一個 repo)

學生從模組 1 建立這個 repo,後續模組往裡面長。**目錄結構是固定的**:

```
myos/
├── Makefile              # 建置規則(模組 1 建立,之後擴充)
├── linker.ld             # 連結腳本(模組 1)
├── include/              # 標頭檔:通用接口都放這
│   ├── types.h           # uint32_t 等自訂型別(freestanding,無 stdint)
│   ├── mmio.h            # MMIO 讀寫 + PBASE
│   ├── list.h            # list_head / container_of（模組 3）
│   ├── char_device.h     # 字元裝置介面（模組 2）
│   ├── irq.h             # irq_chip / request_irq（模組 4）
│   ├── task.h            # task / scheduler（模組 5）
│   └── ...
├── kernel/               # 核心 C 原始碼
│   ├── kmain.c           # C 進入點
│   ├── kprintf.c
│   └── ...
├── arch/aarch64/         # 架構相關(組語)
│   ├── boot.S            # 開機碼（模組 1）
│   ├── vectors.S         # 例外向量（模組 4）
│   └── context.S         # 上下文切換（模組 5）
└── drivers/              # 驅動實作
    ├── uart_pl011.c      # UART（模組 2）
    └── ...
```

---

## 4. 程式風格(刻意向 Linux kernel 靠攏)

新生現在養成的習慣,決定日後讀 kernel 的順暢度。**強制**以下風格:

- **縮排**:Tab(寬度 8),`switch`/`case` 同層;沿用 Linux kernel coding style。
- **命名**:小寫 + 底線(`snake_case`),不用駝峰。型別 `struct char_device`,不用 typedef 藏 struct(與 kernel 習慣一致)。
- **大括號**:函式的 `{` 換行;其他(if/for/while)`{` 不換行。
  ```c
  int uart_putc(char c)
  {
          if (c == '\n')
                  uart_putc('\r');
          return 0;
  }
  ```
- **通用接口一律用 `struct` + 函式指標**,例如:
  ```c
  struct char_device {
          int (*putc)(struct char_device *dev, char c);
          int (*getc)(struct char_device *dev);
          void *priv;   /* 各實作的私有資料 */
  };
  ```
- **MMIO 一律經過封裝**(不散落 volatile 指標),見 `mmio.h`。
- **不使用標準函式庫**:freestanding 環境沒有 `stdio.h`/`stdlib.h`/`string.h`。需要 `memcpy`/`memset` 自己寫在 `kernel/lib.c`。
- **錯誤回傳**:沿用 kernel 慣例,成功回 `0`,失敗回**負的錯誤碼**(自訂 `-EINVAL` 等於 `errno.h`)。

---

## 5. 三個 freestanding 必備小檔(模組 1 就會用到)

### `include/types.h`
```c
#ifndef _TYPES_H
#define _TYPES_H
/* freestanding:沒有 <stdint.h>,自己定義固定寬度型別 */
typedef unsigned char       uint8_t;
typedef unsigned short      uint16_t;
typedef unsigned int        uint32_t;
typedef unsigned long       uint64_t;
typedef signed char         int8_t;
typedef short               int16_t;
typedef int                 int32_t;
typedef long                int64_t;     /* kprintf 的 %d/%ld 會用到有號型別 */
typedef unsigned long       size_t;
typedef unsigned long       uintptr_t;
#define NULL ((void *)0)
#endif
```

### `include/mmio.h`
```c
#ifndef _MMIO_H
#define _MMIO_H
#include "types.h"

#define PBASE 0x3F000000UL          /* RPi3 / QEMU raspi3b 週邊基底 */

/* 對一個 MMIO 暫存器寫入 32-bit;volatile 確保編譯器不最佳化掉 */
static inline void mmio_write(uintptr_t reg, uint32_t val)
{
        *(volatile uint32_t *)reg = val;
}

/* 從一個 MMIO 暫存器讀 32-bit */
static inline uint32_t mmio_read(uintptr_t reg)
{
        return *(volatile uint32_t *)reg;
}
#endif
```

> **為什麼一定要 `volatile`**:MMIO 位址不是普通記憶體,是硬體暫存器。若不加 `volatile`,編譯器會以為「連續讀同一位址結果一樣」而把讀取最佳化掉,或把寫入合併/重排,導致硬體收不到指令。這是新生最常見、也最難查的 bug。

---

## 6. 通用接口總表(整學期陸續實作)

| 介面檔 | 首次出現 | 首個實作 | 對映 Linux |
|---|---|---|---|
| `char_device.h` | 模組 2 | UART (PL011) | `struct file_operations` |
| `irq.h` | 模組 4 | BCM2837 中斷控制器 | `request_irq()` / `irq_chip` |
| `task.h` | 模組 5 | round-robin 排程 | `task_struct` / `schedule()` |
| `list.h` | 模組 3 | 侵入式雙向鏈結 | kernel `list_head` |
| `block_device.h` | 模組 8 | SD/EMMC | `block_device_operations` |
| `vfs.h` | 模組 8 | FAT32 | VFS `inode`/`file` |
| `display.h`(留白) | 模組 2 定義、模組 10 實作 | framebuffer | framebuffer/DRM |

---

## 7. 每個模組教學檔的固定結構

為了品質一致,每份 `modules/NN-*.md` 都照這個骨架寫:

1. **本模組地圖** — 一句話定位 + 前後模組關係
2. **學習目標** — 條列「做完你會…」
3. **先備知識** — 需要先懂什麼(通常指向前一模組)
4. **為什麼需要這個** — 動機,常用「先製造痛點再解決」
5. **核心概念** — 圖解 + 白話解釋
6. **動手做** — 逐步驟,每步都有可執行的完整程式碼
7. **驗收里程碑** — 明確「看到什麼代表成功」
8. **常見坑與除錯** — 新生最容易踩的雷 + 怎麼查
9. **通用接口設計** — 這模組定義/實作了哪個介面,如何對映 Linux
10. **作業** — 題目 + 驗收標準(rubric)
11. **延伸與對映 Linux** — 去 kernel 看對應的真實程式碼
12. **本模組檢查清單** — 學生自我確認

---

## 8. 給授課者的節奏建議

- 一模組約 1~2 週。難點集中在模組 4(中斷)與模組 5(排程),各留 2 週。
- 每模組先示範「痛點」(例如沒有 UART 時除錯有多痛),再引入解法,動機最強。
- 每個里程碑鼓勵(非強制)燒真機,維持動機。
- 作業以「改一個既有機制」為主(換排程策略、加一個 syscall),而非從零寫,降低挫折。
