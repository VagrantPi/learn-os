# 模組 0 — 前導:從 C 到作業系統的斷層

> **本模組地圖**:你會寫 C,但「C 怎麼變成一顆晶片能跑的東西」「沒有作業系統時 C 還剩下什麼」這兩件事還沒接上。這個模組不寫 OS,只補這道斷層,讓後面每一步都站得穩。
>
> 上承:基礎 C 語言。下接:[模組 1 — 開機到點燈](./01-boot-and-blink.md)。

---

## 1. 學習目標

做完這個模組,你會:

- 說得出一段 `.c` 檔案**從原始碼到能執行**中間經過哪些階段,每個階段產生什麼。
- 用 `objdump`、`readelf` 親眼看到「你的 C 變成了什麼組合語言、被放到記憶體哪裡」。
- 理解 **freestanding(獨立環境)** 與 **hosted(有作業系統託管)** 的差別 —— 這是「從 0 寫 OS」的世界觀基礎。
- 看懂並會寫 6~8 條最基本的 AArch64 組合語言。
- 在 QEMU 上跑起一支現成的裸機範例,建立「我真的能讓硬體聽我的」的信心。

---

## 2. 先備知識

- 基礎 C:變數、函式、指標、陣列、`struct`、`if/for/while`。
- 會用終端機執行指令、切換目錄。
- **不需要**先懂組合語言或計算機組織 —— 這個模組會補。

---

## 3. 為什麼需要這個模組(先講一個殘酷的事實)

你以前寫的每一支 C 程式,其實都**站在作業系統的肩膀上**:

```c
#include <stdio.h>
int main(void)
{
        printf("Hello\n");   // 這行為什麼會出現在螢幕上?
        return 0;
}
```

`printf` 不是魔法。它最後會呼叫作業系統提供的**系統呼叫**(在 Linux 上是 `write`),由 OS 把資料送到終端機。`malloc` 跟 OS 要記憶體,`fopen` 請 OS 開檔案。

**現在我們要寫的就是那個「OS」本身。** 所以:

- 沒有 `printf` —— 想印字?自己驅動 UART 硬體。
- 沒有 `malloc` —— 想要記憶體?自己管理整塊實體記憶體。
- 沒有 `main` 被自動呼叫 —— 開機後 CPU 只會傻傻地從某個固定位址開始抓指令執行,那個位址的程式要你自己放。

這就是 **freestanding(獨立環境)**:沒有標準函式庫、沒有作業系統託管、什麼都要自己來。理解這個世界觀,是這門課的起點。

---

## 4. 核心概念一:一段 C 是怎麼變成能跑的東西

很多新生以為「編譯」是一步。其實是**四步**,每一步都有獨立的工具和產物:

```
  hello.c
    │  ① 預處理 (preprocess)   cpp / cc -E
    ▼
  展開 #include、#define 後的純 C
    │  ② 編譯 (compile)        cc -S
    ▼
  hello.s   ← 組合語言(人看得懂的 CPU 指令)
    │  ③ 組譯 (assemble)       as / cc -c
    ▼
  hello.o   ← 目的檔(機器碼 + 尚未確定的位址)
    │  ④ 連結 (link)           ld
    ▼
  a.out / kernel8.elf  ← 可執行檔(位址都填好了)
```

- **② 編譯**:把 C 翻成該 CPU 的組合語言。你的 C 邏輯在這裡變成 `ldr`/`add`/`bl` 這些指令。
- **③ 組譯**:把組合語言變成真正的機器碼(0 和 1),但此時「某個函式在記憶體哪個位址」還不知道,先留空。
- **④ 連結**:把多個 `.o` 拼起來,決定每段程式碼、每個變數**放在記憶體的哪個位址**,把空格填上。**這一步由 `linker.ld`(連結腳本)控制** —— 之後模組 1 你會親手寫一份。

> **關鍵領悟**:一般寫 App 時,位址由作業系統/工具鏈幫你決定,你不用管。但寫 OS 時,**「程式碼放在 `0x80000`、堆疊放哪、BSS 放哪」全部要你自己指定**,因為根本沒有別人幫你決定。連結腳本就是你指定這些的地方。

### 動手看:把上面四步拆開跑一次

```bash
# 準備一支最普通的 hello.c(這步還是用你電腦本機的 gcc/clang,先建立感覺)
cat > hello.c <<'EOF'
int add(int a, int b)
{
        return a + b;
}
EOF

# ① 只做預處理,看 #include/#define 展開後的樣子
cc -E hello.c | head

# ② 只編譯到組合語言,打開 hello.s 看看你的 C 變成什麼
#    加 --target=aarch64-elf:直接產生「樹莓派用的 AArch64 ELF」,
#    這樣不管你用 macOS、Linux 或 Windows(WSL),看到的組語都一樣
clang --target=aarch64-elf -S -O0 hello.c -o hello.s

# ③ 組譯成目的檔
clang --target=aarch64-elf -c hello.c -o hello.o

# 看 hello.o 裡的機器碼與符號
llvm-objdump -d hello.o      # 反組譯:機器碼 ↔ 組合語言對照
llvm-readelf -s hello.o      # 符號表:有哪些函式/變數
```

> **macOS 注意**:系統沒有 `readelf`,而且本機 `cc` 產生的是 Mach-O 格式(不是 ELF)。
> 請用 Homebrew 的 LLVM 工具(`brew install llvm`,它是 keg-only,
> 工具在 `$(brew --prefix llvm)/bin/`,建議把這個目錄加進 `PATH`)。
> Linux 上的 `objdump`/`readelf` 看 AArch64 檔要用 `aarch64-linux-gnu-` 前綴版本,或一樣用 `llvm-` 版本。

**請務必真的打開 `hello.s` 看**。你會發現 `return a + b;` 變成了幾條 `ldr`/`add`/`str`。這一刻「C 不是魔法,是一層薄薄的翻譯」會變得很具體。

---

## 5. 核心概念二:一支程式在記憶體裡長什麼樣(段 / segment)

編譯出來的程式,記憶體被切成幾個**段 (section)**,每段用途不同。這是後面所有記憶體管理的基礎詞彙:

| 段 | 放什麼 | 特性 |
|---|---|---|
| `.text` | 程式碼(機器指令) | 唯讀、可執行 |
| `.rodata` | 唯讀常數(如字串字面值 `"hello"`) | 唯讀 |
| `.data` | 有初始值的全域/靜態變數 | 可讀寫,佔映像檔空間 |
| `.bss` | **沒有**初始值(或初始為 0)的全域/靜態變數 | 可讀寫,**不佔映像檔空間**,開機時要自己清零 |
| stack(堆疊) | 區域變數、函式呼叫返回位址 | 向下成長 |
| heap(堆積) | `malloc` 來的(OS 裡是自己管的動態記憶體) | 向上成長 |

> **為什麼 `.bss` 要「自己清零」很重要**:`.bss` 在映像檔裡不佔空間(不然一個 1MB 的全域陣列會讓你的映像檔多 1MB)。C 標準保證未初始化的全域變數是 0,但**那個「保證」在一般程式是由啟動碼(crt0)幫你清的**。我們沒有 crt0,所以模組 1 你會在開機組語裡**親手把 `.bss` 清零**。忘記清零 → 全域變數帶著開機時的垃圾值 → 詭異的 bug。這是裸機新手第一個經典坑。

用 `readelf` 看真實的段:

```bash
llvm-readelf -S hello.o      # -S(大寫)列出所有 section 與大小
```

---

## 6. 核心概念三:計算機組織極簡版(30 分鐘版)

你不需要修完一整門計算機組織,但需要這幾個心智模型:

1. **CPU 只會做一件事**:不斷「從記憶體某位址抓一條指令 → 執行 → 抓下一條」。這個「下一條在哪」存在一個叫 **PC(Program Counter)** 的暫存器裡。
2. **暫存器 (register)**:CPU 內部一小撮超快的儲存格。AArch64 有 31 個通用暫存器 `x0`~`x30`(64-bit),做運算前要先把資料從記憶體 `ldr`(load)進暫存器,算完再 `str`(store)回記憶體。
3. **記憶體是一條位址連續的大陣列**:每個位址放一個 byte。程式碼、資料、堆疊,全都住在這條陣列的不同區段。
4. **開機的真相**:通電後 CPU 沒有作業系統、沒有 `main`,它只是**從一個晶片廠商固定的位址開始抓指令**。在樹莓派上,GPU 韌體會先把我們的 `kernel8.img` 載到 `0x80000` 然後讓 CPU 從那裡開始跑。**那第一條指令,就是我們模組 1 要寫的東西。**

### AArch64 最小組語集(先會這 8 條就夠開場)

| 指令 | 意思 | 例子 |
|---|---|---|
| `mov` | 把值放進暫存器 | `mov x0, #5` → x0 = 5 |
| `ldr` | 從記憶體載入到暫存器 | `ldr x0, [x1]` → x0 = *x1 |
| `str` | 把暫存器存回記憶體 | `str x0, [x1]` → *x1 = x0 |
| `add`/`sub` | 加/減 | `add x0, x1, x2` → x0 = x1 + x2 |
| `cmp` | 比較(設定旗標) | `cmp x0, #0` |
| `b` | 無條件跳躍 | `b label` |
| `b.eq`/`b.ne` | 條件跳躍(接在 cmp 後) | `b.ne 1f` |
| `bl` | 呼叫函式(跳並記返回位址) | `bl kmain` |
| `ret` | 從函式返回 | `ret` |

> 讀法小抄:`1f` 是「往前(forward)找標號 `1:`」,`1b` 是「往後(backward)」。這是組語裡常見的匿名區域標號。

---

## 7. 動手做:在 QEMU 跑起第一支裸機程式

這一節的目的**不是**理解每一行(那是模組 1 的事),而是**先把工具鏈與 QEMU 跑通**,拿到「我能讓硬體動」的第一次成功體驗。

### 步驟 1:確認工具鏈可用

```bash
# 確認 QEMU 有 AArch64 與樹莓派機型
qemu-system-aarch64 --version
qemu-system-aarch64 -M help | grep -i raspi     # 應看到 raspi3b 等

# 確認交叉編譯器可用(GCC 路線或 LLVM 路線擇一)
aarch64-elf-gcc --version   2>/dev/null || \
clang --target=aarch64-elf --version
```

若缺工具,回頭看 [`../CONVENTIONS.md`](../CONVENTIONS.md) 第 2 節。

### 步驟 2:一支「能被 QEMU 印字」的最小程式

> 完整可跑的檔案(含 Makefile)放在 [`../examples/00-prelude/`](https://github.com/VagrantPi/learn-os/tree/main/examples/00-prelude):`make run` 執行、`make test` 自動驗證。

這裡給一支**故意極簡**的範例:開機後直接對 UART 硬體暫存器寫字元。細節模組 1、2 才解釋,現在只求跑起來。

`boot.S`:
```asm
.section ".text.boot"        // 放到最前面(由 linker.ld 保證)
.global _start
_start:
        // 只讓主核心(core 0)繼續,其餘核心停住
        mrs     x0, mpidr_el1
        and     x0, x0, #3
        cbnz    x0, halt         // core id != 0 → 去 halt
        // 設定堆疊指標到 0x80000(程式碼載入點以下往低位址長)
        ldr     x1, =_start
        mov     sp, x1
        bl      kmain            // 跳進 C
halt:
        wfe                      // 等事件(等於低功耗停住)
        b       halt
```

`kmain.c`:
```c
#define UART0_DR   0x3F201000     // PL011 UART 資料暫存器(RPi3)
static void putc(char c)
{
        *(volatile unsigned int *)UART0_DR = c;
}
void kmain(void)
{
        const char *s = "Hello from bare metal!\n";
        while (*s)
                putc(*s++);
        while (1)
                ;                // 印完就停在這
}
```

`linker.ld`:
```
ENTRY(_start)
SECTIONS
{
        . = 0x80000;             /* kernel 載入位址 */
        .text : { KEEP(*(.text.boot)) *(.text*) }
        .rodata : { *(.rodata*) }
        .data : { *(.data*) }
        .bss  : { *(.bss*) }
}
```

### 步驟 3:編譯、連結、執行

```bash
# 用 LLVM 路線(macOS 友善);GCC 路線把 clang/ld.lld 換成 aarch64-elf-gcc/ld 即可
clang --target=aarch64-elf -ffreestanding -nostdlib -c boot.S  -o boot.o
clang --target=aarch64-elf -ffreestanding -nostdlib -c kmain.c -o kmain.o
ld.lld -T linker.ld boot.o kmain.o -o kernel8.elf

# 直接餵 ELF 給 QEMU,序列埠導到你的終端機
# -display none:不開模擬螢幕視窗(我們只看序列埠)
qemu-system-aarch64 -M raspi3b -display none -serial stdio -kernel kernel8.elf
```

**你應該看到終端機印出 `Hello from bare metal!`。** 程式印完就停住不會自己結束,在終端機按 `Ctrl-C` 結束 QEMU。

> 用 `-serial stdio` 時 `Ctrl-A X` 不會作用(那是 `-nographic` 模式的按鍵)。若想用 `Ctrl-A X`,改成 `qemu-system-aarch64 -M raspi3b -nographic -kernel kernel8.elf`。
>
> `ld.lld` 在 macOS 要另外裝:`brew install lld`(Xcode 附的 clang 可以編譯 AArch64,但沒有附 `ld.lld`)。

---

## 8. 驗收里程碑

- ✅ 你能說出 `.c → .s → .o → .elf` 四步各做什麼。
- ✅ 你打開過 `hello.s`,看過自己的 C 變成組語。
- ✅ 你用 `readelf -S` 看過 `.text/.data/.bss` 的存在。
- ✅ QEMU 終端機印出了 `Hello from bare metal!`。

只要第 4 點成功,你已經站在「能對硬體下令」的起點了。

---

## 9. 常見坑與除錯

| 症狀 | 多半原因 | 解法 |
|---|---|---|
| `qemu-system-aarch64: command not found` | 沒裝 QEMU | `brew install qemu` |
| `ld.lld: command not found` | macOS 的 Xcode 沒附 lld | `brew install lld` |
| `readelf: command not found` | macOS 沒有 readelf | 用 `llvm-readelf`(`brew install llvm`) |
| QEMU 開了但什麼都沒印 | 忘了 `-serial stdio`,或 UART 基底位址不對 | 確認機型 `raspi3b`、位址 `0x3F201000` |
| 連結報 `undefined symbol kmain` | `.o` 沒都餵給 `ld`,或函式名拼錯 | 檢查 `ld.lld` 那行有沒有 `kmain.o` |
| 編譯報找不到 `stdio.h` | 用了標準函式庫 | 加 `-ffreestanding -nostdlib`,別 `#include <stdio.h>` |
| 印出亂碼 | UART 未初始化就送資料(QEMU 通常容忍,真機不行) | 模組 2 會正式初始化 UART |

> **除錯心法(整學期通用)**:裸機沒有 `printf` 可用時,你能觀察的只有「有沒有輸出、輸出到哪一步」。所以我們**最優先做 UART**(模組 2),它是你整學期的眼睛。在那之前,QEMU + GDB 是你的另一雙眼睛。

### 用 GDB 單步看開機(強烈建議玩一次)

```bash
# 終端機 A:讓 QEMU 停在第一條指令等 GDB
qemu-system-aarch64 -M raspi3b -display none -serial stdio -kernel kernel8.elf -S -s

# 終端機 B(Linux:gdb-multiarch 或 aarch64-elf-gdb):
gdb-multiarch kernel8.elf -ex 'target remote :1234'
(gdb) break kmain
(gdb) continue
(gdb) info registers        # 看暫存器
(gdb) stepi                 # 一次執行一條指令
```

macOS 不必另裝 GDB,系統內建的 **LLDB** 也能連 QEMU:

```bash
lldb kernel8.elf
(lldb) gdb-remote 1234
(lldb) breakpoint set -n kmain
(lldb) continue
(lldb) register read pc sp  # 應看到 pc 在 kmain、sp = 0x80000
(lldb) si                   # 一次執行一條指令
```

親眼看 PC 從 `0x80000` 開始、`sp` 被設好、跳進 `kmain` —— 這比任何投影片都有說服力。

---

## 10. 通用接口設計(本模組的預告)

這個模組還沒有正式介面,但你已經看到一個雛形:`putc()`。

在模組 2,我們會把這個「印一個字元」的能力**抽象成一個通用介面** `struct char_device`,而 UART 只是它的第一個實作。將來的 framebuffer 螢幕、除錯 console,都會實作同一個介面 —— **這就是我們「先不做 GUI 但預留通用接口」的第一顆種子**。

---

## 11. 作業

### 作業 0-1(必做):跑通並回報
把第 7 節跑通,截圖 `Hello from bare metal!`,並用**自己的話**寫 200 字說明「這支程式從 QEMU 啟動到印出字元,大概發生了什麼」。

**驗收標準**:能提到「GPU 韌體載入到 0x80000 → 執行 `_start` → 設堆疊 → 跳 `kmain` → 寫 UART 暫存器」的大致流程即可,用詞不必精確。

### 作業 0-2(必做):讀你自己的組語
把 `kmain.c` 用 `clang --target=aarch64-elf -S -O0 kmain.c -o kmain.s`,打開 `kmain.s`,找出「`while (*s)` 迴圈」對應的組語,標出哪幾條在做「載入字元、判斷是否為 0、跳出迴圈」。

**驗收標準**:能圈出對應的「載字元」(`ldrb`,b 代表一次載 1 byte)與「判 0 跳出」的指令。不同編譯器版本寫法不同:可能是 `cbz`、`cmp`+`b.eq`,或 clang -O0 常見的 `subs`+`cset`+`tbnz`(先算出「是否不等於 0」存成 0/1,再測那個位元決定跳不跳),三種都算對,重點是說得出它在做什麼。

### 作業 0-3(挑戰):改字串 + 改成印兩次
不看模組 1,試著自己把訊息改成你的名字,並讓它印兩次。**驗收標準**:QEMU 印出兩行你的名字。

---

## 12. 延伸與對映 Linux

- **對映**:你剛剛手動做的「編譯→連結→產生映像」,正是 Linux kernel `make` 在做的事,只是規模大幾萬倍。Linux 也有自己的連結腳本(`vmlinux.lds`)決定 kernel 各段位址。
- **去看看**:用 [Bootlin Elixir](https://elixir.bootlin.com/linux/latest/source) 搜 `arch/arm64/kernel/head.S` —— 那是 Linux 在 AArch64 的**開機組語**,和你模組 1 要寫的 `boot.S` 是同一類東西(檢查 CPU、設堆疊、清 BSS、跳進 C 的 `start_kernel`)。現在看不懂沒關係,做完模組 1 再回來看,你會認得出骨架。

---

## 13. 本模組檢查清單

- [ ] 能講出編譯四階段與各自產物
- [ ] 知道 `.text/.rodata/.data/.bss` 各放什麼,並知道 `.bss` 要清零
- [ ] 認得 8 條基本 AArch64 指令
- [ ] 工具鏈(交叉編譯器 + QEMU)在你機器上可用
- [ ] QEMU 印出 `Hello from bare metal!`
- [ ] 用 GDB 單步看過開機流程(建議)
- [ ] 完成作業 0-1、0-2

做完以上,前往 **[模組 1 — 開機到點燈](./01-boot-and-blink.md)**,這次我們會把上面「跑起來就好」的每一行都拆開講清楚,並建立整學期共用的專案骨架。
