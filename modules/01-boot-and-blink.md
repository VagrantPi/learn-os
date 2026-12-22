# 模組 1 — 開機到點燈(Bare Metal Hello)

> **本模組地圖**:模組 0 讓你「跑起來就好」,這裡我們把開機的每一行拆開講清楚,並建立**整學期共用的專案骨架**。做完你會有一個能開機、能對硬體輸出、結構乾淨的核心雛形。
>
> 上承:[模組 0 — 前導](./00-prelude.md)。下接:[模組 2 — UART 與 kprintf](./02-uart-kprintf.md)。

---

## 1. 學習目標

做完這個模組,你會:

- 完整理解**開機流程**:從 GPU 韌體載入 `kernel8.img`,到 CPU 執行第一條指令,到跳進 C。
- 會寫並看懂**開機組語 `boot.S`**:多核心處理、設定堆疊、清 `.bss`、跳進 `kmain`。
- 會寫**連結腳本 `linker.ld`**,親手決定核心各段放在記憶體哪裡。
- 會寫一份可擴充的 **Makefile**,一鍵編譯 → 連結 → 產生映像 → 跑 QEMU。
- 理解 **MMIO(記憶體映射 I/O)**:對硬體下令 = 對特定記憶體位址讀寫。
- 建立整學期共用的專案骨架(`include/ kernel/ arch/ drivers/`)。

---

## 2. 先備知識

- [模組 0](./00-prelude.md):編譯四階段、段(section)、`.bss` 要清零、8 條基本組語、MMIO 的直覺。
- 讀過 [`../CONVENTIONS.md`](../CONVENTIONS.md) 第 1、3、5 節(平台參數、專案骨架、freestanding 小檔)。

---

## 3. 為什麼開機這麼麻煩(動機)

一般寫 App:作業系統把你的 `main` 準備好環境再呼叫,堆疊、全域變數清零、標準函式庫,全都就緒。

寫 OS:**通電那一刻什麼都沒有**。CPU 從 GPU 指定的位址抓第一條指令時:

- **堆疊指標(sp)是亂的** —— 你連呼叫一個 C 函式都不行(函式呼叫要用堆疊存返回位址)。
- **`.bss` 沒清零** —— 你的全域變數帶著垃圾值。
- **有 4 個 CPU 核心同時醒來** —— 若不處理,4 個核心會同時跑你的核心程式,一開始就是災難。

所以在跳進 C 之前,`boot.S` 必須**親手把環境準備好**。這就是開機組語存在的理由,也是為什麼它非用組語不可(此時還沒有能跑 C 的環境)。

---

## 4. 核心概念一:樹莓派的開機流程

樹莓派的開機**不是 CPU 先動,是 GPU 先動**(這點很反直覺):

```
通電
 │
 ▼
GPU 執行晶片內建的第一段程式 (bootcode)
 │  讀 SD 卡
 ▼
GPU 載入 start.elf(GPU 韌體) + config.txt
 │
 ▼
GPU 在 SD 卡根目錄找 kernel8.img
 │  ( "8" → 以 AArch64 64-bit 模式 )
 ▼
把 kernel8.img 載入到實體位址 0x80000
 │
 ▼
讓 4 個 ARM 核心從 0x80000 開始執行  ← 這就是我們的 _start
```

> **關鍵數字 `0x80000`**:記牢它。這是我們核心的起點,`linker.ld` 裡 `. = 0x80000;` 就是在告訴連結器「把程式碼從這個位址開始排」。若這個位址和 GPU 載入的位址不一致,開機就會跳到錯的地方。
>
> 在 QEMU `-M raspi3b` 且用 `-kernel kernel8.elf` 時,QEMU 會幫你模擬這個載入流程,一樣把進入點放到 `0x80000`。

---

## 5. 核心概念二:MMIO —— 對硬體下令就是讀寫記憶體位址

CPU 怎麼「控制」一顆硬體(GPIO 腳位、UART)?答案是 **MMIO(Memory-Mapped I/O)**:硬體的控制暫存器被「映射」到一段特殊的記憶體位址。**你對那個位址寫值,等於對硬體下命令;讀那個位址,等於問硬體狀態。**

例如 RPi3 的 GPIO 控制暫存器在 `0x3F200000` 起。想讓某支腳位輸出高電位,就是往對應暫存器寫特定的 bit。

這也是為什麼 [`mmio.h`](../CONVENTIONS.md) 裡 `mmio_write/mmio_read` 一定要 `volatile`:這些位址不是普通記憶體,編譯器不能自作聰明地最佳化掉讀寫。

```
       CPU 位址空間
   0x00000000 ┌──────────────┐
              │  一般 RAM     │  ← 你的程式碼、堆疊、變數
   0x00080000 │  (kernel)    │
              │      ...      │
   0x3F000000 ├──────────────┤  ← PBASE:週邊區從這開始
   0x3F200000 │  GPIO 暫存器  │  ← 寫這裡 = 控制腳位
   0x3F201000 │  UART 暫存器  │  ← 寫這裡 = 送字元
              └──────────────┘
```

---

## 6. 動手做:建立專案骨架

依 [`../CONVENTIONS.md`](../CONVENTIONS.md) 第 3 節建立目錄。從現在起,整學期都往這個 repo 長。

```bash
mkdir -p myos/{include,kernel,arch/aarch64,drivers}
cd myos
git init          # 這是你整學期的作品,從第一天就版本控制
```

先放入 [`../CONVENTIONS.md`](../CONVENTIONS.md) 第 5 節的兩個檔:`include/types.h`、`include/mmio.h`。

---

## 7. 動手做:`boot.S`(逐行講解)

`arch/aarch64/boot.S`:

```asm
.section ".text.boot"          // 放進特殊段,linker.ld 會把它排在最前面(0x80000)
.global _start

_start:
        // ── 步驟 1:只留主核心(core 0),其餘 3 核停住 ──
        mrs     x0, mpidr_el1  // 讀「多處理器親和暫存器」,低位含核心編號
        and     x0, x0, #3     // 取最低 2 bit = core id (0~3)
        cbz     x0, core0      // core id == 0 → 跳去 core0 繼續
        // 其餘核心:進入低功耗等待迴圈,先不用它們(模組 10 才做 SMP)
hang:
        wfe                    // Wait For Event,省電地停住
        b       hang

core0:
        // ── 步驟 2:設定堆疊指標 ──
        // 堆疊往低位址成長,把 sp 設在 _start(0x80000)之下,
        // 這樣堆疊使用 0x80000 以下的空間,不會踩到程式碼。
        ldr     x0, =_start
        mov     sp, x0

        // ── 步驟 3:清零 .bss ──
        // 全域/靜態的未初始化變數都在 .bss,C 標準保證它們是 0,
        // 但沒人幫我們清,得自己來。__bss_start / __bss_end 由 linker.ld 提供。
        ldr     x0, =__bss_start
        ldr     x1, =__bss_end
1:      cmp     x0, x1
        b.ge    2f             // x0 >= x1 → 清完了
        str     xzr, [x0]      // 把 0(xzr 是永遠為 0 的暫存器)寫入 *x0
        add     x0, x0, #8     // 前進 8 bytes(一次清一個 64-bit)
        b       1b
2:
        // ── 步驟 4:跳進 C 世界 ──
        bl      kmain          // 呼叫 C 的 kmain()
        // kmain 理論上不會返回;萬一返回了,停住以免亂跑
        b       hang
```

**逐點說明**:
- `mrs x0, mpidr_el1`:`mrs` 是「讀系統暫存器」。`mpidr_el1` 的最低 2 bit 是核心編號。四核同時執行到這,只有 core 0 通過。
- `mov sp, x0`:沒有堆疊就不能呼叫 C 函式,這步是進 C 前的必要準備。
- **清 `.bss` 迴圈**:`str xzr, [x0]` 把 0 寫進去,`b 1b` 往回跳到標號 `1:`,直到 `x0` 追上 `__bss_end`。
- `bl kmain`:`bl` = branch with link,跳過去並把返回位址存進 `x30`,這樣 C 裡 `ret` 才知道回哪。

---

## 8. 動手做:`linker.ld`(逐段講解)

`linker.ld`:

```
ENTRY(_start)                 /* 進入點符號 */

SECTIONS
{
        . = 0x80000;          /* 定位計數器:從 0x80000 開始排 */

        .text : {
                KEEP(*(.text.boot))   /* 開機碼放最前面,KEEP 防止被最佳化移除 */
                *(.text*)             /* 其餘所有程式碼 */
        }

        .rodata : { *(.rodata*) }     /* 唯讀資料:字串字面值等 */

        .data : { *(.data*) }         /* 有初值的全域變數 */

        /* .bss:未初始化全域變數。用符號標出頭尾,給 boot.S 清零用 */
        . = ALIGN(8);
        __bss_start = .;
        .bss : { *(.bss*) *(COMMON) }
        . = ALIGN(8);
        __bss_end = .;

        . = ALIGN(4096);
        __end = .;            /* 核心映像結束位址,之後記憶體配置器會用到 */
}
```

**逐點說明**:
- `. = 0x80000;`:`.` 是「目前排到哪個位址」。設成 `0x80000` 讓第一段程式碼落在 GPU 載入點。
- `KEEP(*(.text.boot))`:確保 `_start` 排在最前面(位址就是 `0x80000`),而且不被連結器當成無用程式碼刪掉。
- `__bss_start` / `__bss_end`:這兩個符號**沒有實體變數**,只是「位址標記」,讓 `boot.S` 知道要清零的範圍。這是組語與連結腳本協作的經典手法。
- `__end`:標記核心佔用到哪,模組 3 的記憶體配置器會從這之後開始分配 heap。

> **概念連線**:回想模組 0 說「寫 OS 時位址要自己決定」—— 這份 `linker.ld` 就是你「決定位址」的地方。每一段放哪、對齊多少,全在你手上。

---

## 9. 動手做:最小輸出 + `kmain.c`

模組 1 先給一個**最陽春的 `putc`**(直接寫 UART 資料暫存器),證明「我們進到 C 而且能對硬體輸出」。完整、正確初始化的 UART 驅動留到模組 2。

`kernel/kmain.c`:
```c
#include "types.h"
#include "mmio.h"

#define UART0_DR (PBASE + 0x201000)   /* PL011 UART 資料暫存器 */

/* 極簡輸出:直接把字元塞進 UART 資料暫存器。
 * QEMU 不需初始化就能收;真機需先初始化(模組 2 補) */
static void early_putc(char c)
{
        if (c == '\n')
                early_putc('\r');     /* 終端機習慣:換行要配歸位 */
        mmio_write(UART0_DR, (uint32_t)c);
}

static void early_puts(const char *s)
{
        while (*s)
                early_putc(*s++);
}

void kmain(void)
{
        early_puts("=======================================\n");
        early_puts("  myos: booted into C successfully!\n");
        early_puts("  stack ok, bss cleared, we are alive.\n");
        early_puts("=======================================\n");

        while (1)                     /* 核心不 return,停在這 */
                ;
}
```

---

## 10. 動手做:Makefile

`Makefile`(用 LLVM 路線;GCC 路線見註解):

```makefile
# ── 工具鏈(LLVM 路線,macOS 友善) ──
CC      := clang
LD      := ld.lld
# macOS 的 Homebrew llvm 是 keg-only:PATH 找不到 llvm-objcopy 時,自動去 brew 的路徑找
OBJCOPY := $(shell command -v llvm-objcopy 2>/dev/null || echo $$(brew --prefix llvm 2>/dev/null)/bin/llvm-objcopy)
TARGET  := --target=aarch64-elf
# GCC 路線改成:
#   CC := aarch64-elf-gcc ; LD := aarch64-elf-ld ; OBJCOPY := aarch64-elf-objcopy
#   並把 $(TARGET) 移除

# ── 編譯旗標 ──
# -ffreestanding：沒有標準函式庫環境
# -nostdlib     ：不連結標準函式庫
# -mgeneral-regs-only：先不用浮點/SIMD(中斷處理前不想煩惱它們)
CFLAGS  := $(TARGET) -ffreestanding -nostdlib -mgeneral-regs-only \
           -Wall -Wextra -O2 -Iinclude
LDFLAGS := -T linker.ld

# ── 來源檔 ──
SRCS_S  := arch/aarch64/boot.S
SRCS_C  := kernel/kmain.c
OBJS    := $(SRCS_S:.S=.o) $(SRCS_C:.c=.o)

all: kernel8.img

%.o: %.S
	$(CC) $(CFLAGS) -c $< -o $@
%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

kernel8.elf: $(OBJS) linker.ld
	$(LD) $(LDFLAGS) $(OBJS) -o $@

kernel8.img: kernel8.elf
	$(OBJCOPY) -O binary $< $@

QEMU    := qemu-system-aarch64 -M raspi3b -display none -serial stdio

# 跑 QEMU(序列埠導到終端機,Ctrl-C 結束)
run: kernel8.elf
	$(QEMU) -kernel $<

# 跑 QEMU 並等除錯器(另開終端:lldb / gdb-multiarch 連 :1234)
debug: kernel8.elf
	$(QEMU) -kernel $< -S -s

# 自動驗證:跑 5 秒,比對 UART 輸出(腳本在教材 repo 的 tools/)
test: kernel8.elf
	../tools/qemu-test.sh $< 'myos: booted into C successfully!'

clean:
	rm -f $(OBJS) kernel8.elf kernel8.img

.PHONY: all run debug test clean
```

執行:
```bash
make run
```

> **Makefile 小提醒**:recipe 那幾行(`$(CC) ...`、`$(LD) ...`)開頭**必須是 Tab**,不能是空白,否則 make 會報 `missing separator`。從網頁複製貼上最常踩到。

---

## 11. 驗收里程碑

跑 `make run`,QEMU 終端機應印出:

```
=======================================
  myos: booted into C successfully!
  stack ok, bss cleared, we are alive.
=======================================
```

看到這段,代表:**開機組語正確設好堆疊、清好 `.bss`、成功跳進 C、且能透過 MMIO 對 UART 輸出**。這是你第一個「真正自己開機」的核心。

### (選做)真機點燈
在真樹莓派上,ACT 綠燈的控制較複雜(RPi3 透過 GPIO 擴充器,需 mailbox)。給新生的簡單版是:**在某支 GPIO 腳位(如 GPIO 21)接一顆外接 LED**,把腳位設為輸出、拉高。程式碼骨架:

```c
/* GPIO 21 設為輸出並拉高的最小示範(細節模組 8 驅動框架再標準化) */
#define GPFSEL2   (PBASE + 0x200008)   /* GPIO 20~29 功能選擇 */
#define GPSET0    (PBASE + 0x20001C)   /* 設定(拉高)GPIO 0~31 */
static void led_on(void)
{
        uint32_t r = mmio_read(GPFSEL2);
        r &= ~(7 << 3);                /* 清 GPIO21 的 3 個功能 bit */
        r |=  (1 << 3);                /* 001 = 設為輸出 */
        mmio_write(GPFSEL2, r);
        mmio_write(GPSET0, 1 << 21);   /* 拉高 GPIO21 → LED 亮 */
}
```

> QEMU 不模擬 LED,所以**主里程碑用 UART 輸出**;真機點燈當作額外的成就感獎勵。

---

## 12. 常見坑與除錯

| 症狀 | 原因 | 解法 |
|---|---|---|
| 完全沒輸出 | `.text.boot` 沒排最前面,或進入點不對 | 檢查 `linker.ld` 的 `KEEP(*(.text.boot))` 與 `ENTRY(_start)` |
| 進到 `kmain` 就當掉/重開 | 堆疊沒設好就呼叫函式 | 確認 `boot.S` 有 `mov sp, x0` 且在 `bl kmain` 之前 |
| 全域變數是垃圾值 | 忘了清 `.bss`,或 `__bss_start/end` 對齊錯 | 檢查清零迴圈與 linker 的 `ALIGN(8)` |
| 只印一半就卡住 | 通常是堆疊踩到程式碼(記憶體佈局問題) | 用 GDB 看 `sp` 值是否合理 |
| `undefined symbol __bss_start` | linker.ld 沒定義該符號,或 boot.S 拼錯 | 對照第 8 節符號名 |
| 四核心亂跑、行為隨機 | 沒做「只留 core 0」 | 檢查 `mpidr_el1` 判斷那段 |

### 用 GDB 驗證每一步

```bash
make debug         # 終端 A
# 終端 B(Linux 用 gdb-multiarch;macOS 用 lldb,指令對照見下):
gdb-multiarch kernel8.elf -ex 'target remote :1234'
(gdb) break _start
(gdb) continue
(gdb) info registers sp          # 設堆疊前後看 sp 變化
(gdb) break kmain
(gdb) continue                   # 確認有跳進 C
(gdb) x/4i $pc                   # 看目前 PC 附近 4 條指令
```

| GDB | LLDB(macOS) |
|---|---|
| `target remote :1234` | `gdb-remote 1234` |
| `break kmain` | `breakpoint set -n kmain`(或 `b kmain`) |
| `info registers sp` | `register read sp` |
| `x/4i $pc` | `disassemble -s $pc -c 4` |
| `stepi` | `si` |

> **教學建議**:讓學生「故意」把清 `.bss` 那段註解掉,加一個未初始化全域變數並印它,觀察垃圾值;再還原,體會「為什麼要清零」。痛過一次就記住了。
>
> ⚠️ **QEMU 的 RAM 開機時全是 0**,所以在 QEMU 上就算不清 `.bss`,變數也「剛好」是 0 —— 看不到垃圾值(真機才會)。要在 QEMU 重現,先用 `llvm-nm kernel8.elf | grep g_counter` 查出變數位址,再讓 QEMU 開機前往那裡塞垃圾:
> ```bash
> qemu-system-aarch64 -M raspi3b -display none -serial stdio -kernel kernel8.elf \
>     -device loader,addr=0x80240,data=0xdeadbeef,data-len=4   # 位址換成你查到的
> ```
> 有清 `.bss` → 仍印 0;註解掉清零迴圈 → 印出非 0。這也順便說明「模擬器跑得過,真機不一定」。

---

## 13. 通用接口設計

模組 1 還沒有正式介面,但你已埋下伏筆:`early_putc()`。它**寫死了「輸出 = 寫 UART 暫存器」**。

模組 2 的第一件事,就是把這個能力抽象成:

```c
struct char_device {
        int (*putc)(struct char_device *dev, char c);
        int (*getc)(struct char_device *dev);
        void *priv;
};
```

UART 成為它的第一個實作。這個介面對映 Linux 的 `struct file_operations` —— 之後 framebuffer console、除錯埠,都實作同一介面。**這就是「先不做 GUI 但預留通用接口」的具體落地。**

---

## 14. 作業

### 作業 1-1(必做):完整重建骨架
不複製貼上,**自己打一遍** `boot.S / linker.ld / kmain.c / Makefile`,`make run` 印出開機訊息。
**驗收**:終端機出現第 11 節的四行輸出;`git log` 有一個 commit。

### 作業 1-2(必做):證明 `.bss` 清零有效
加一個全域變數 `int g_counter;`(不給初值),在 `kmain` 開頭印出它的值(先寫個把整數轉字串印出的小函式,或簡單印是否為 0)。
**驗收**:印出的值是 0。再故意把清 `.bss` 那段註解掉,用第 12 節的 `-device loader` 方法先往該位址塞垃圾,說明你觀察到什麼,以及為什麼不塞垃圾時 QEMU 上看不出差別。

### 作業 1-3(必做):看懂記憶體佈局
用 `llvm-readelf -S kernel8.elf` 與 `llvm-nm kernel8.elf | sort`(GCC 路線:`aarch64-elf-readelf`/`aarch64-elf-nm`),找出 `_start`、`__bss_start`、`__bss_end`、`__end` 的實際位址,畫一張核心的記憶體佈局圖(手畫即可)。
**驗收**:圖上標出各段位址,且 `_start` == `0x80000`。

### 作業 1-4(挑戰):延遲閃爍
若你有真機與外接 LED,寫一個 `delay(n)` 迴圈,讓 LED 每秒閃一次(先用忙等 `for` 迴圈估時,計時器中斷模組 4 才做)。
**驗收**:真機上 LED 規律閃爍。

---

## 15. 延伸與對映 Linux

- **對映**:去 [Bootlin Elixir](https://elixir.bootlin.com/linux/latest/source/arch/arm64/kernel/head.S) 看 `arch/arm64/kernel/head.S`。你會看到 Linux 的開機組語也在做**幾乎一樣的事**:讀 `mpidr` 判斷 CPU、設堆疊、準備環境、最後 `b start_kernel`(相當於我們的 `bl kmain`)。
- 對映 `linker.ld` ↔ Linux 的 `arch/arm64/kernel/vmlinux.lds.S`:一樣用連結腳本決定 kernel 各段位址,一樣有 `__bss_start/__bss_stop` 符號。
- **領悟**:你剛做的不是玩具的簡化版,而是**同一件事的最小真實版**。這正是這門課「看得懂 Linux」的設計用意。

---

## 16. 本模組檢查清單

- [ ] 能講出樹莓派開機流程(GPU → 載入 kernel8.img → 0x80000 → _start)
- [ ] `boot.S` 四步驟(留 core0、設 sp、清 bss、跳 kmain)都懂為什麼
- [ ] 會寫 `linker.ld` 並解釋 `. = 0x80000` 與 `__bss_start/end` 的作用
- [ ] 理解 MMIO:對硬體下令 = 讀寫特定位址
- [ ] `make run` 成功印出開機訊息
- [ ] 完成作業 1-1、1-2、1-3
- [ ] 看過 Linux 的 `head.S`,認得出骨架相似

做完以上,前往 **[模組 2 — UART 與 kprintf](./02-uart-kprintf.md)**,我們會正式初始化 UART、建立 `char_device` 通用介面,並打造你整學期的除錯利器 `kprintf`。
