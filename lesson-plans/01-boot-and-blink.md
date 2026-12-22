# 教案 — 第 2 週|模組 1：開機到點燈

> 學生教材：[`modules/01-boot-and-blink.md`](../modules/01-boot-and-blink.md)
> 參考實作：[`myos/`](https://github.com/VagrantPi/learn-os/tree/main/myos) 的 tag `m01`(`git checkout m01 -- myos && cd myos && make test`)

## 本週目標

做完這週，學生能：

1. 說出樹莓派的開機流程：GPU 韌體 → 載入 `kernel8.img` → 跳到 `0x80000` → `_start`。
2. 解釋 `boot.S` 的四個步驟：只留 core 0、設 sp、清 `.bss`、`bl kmain`。每一步都要講得出「少了它會怎樣」。
3. 寫出 `linker.ld`，並說明 `. = 0x80000`、`KEEP`、`__bss_start/__bss_end` 的用途。
4. 建立整學期共用的 `myos/` 骨架，做出第一個 git commit。

## 課前準備(授課者)

- [ ] `git checkout m01` 後在 `myos/` 跑 `make test`，確認 PASS。
- [ ] 準備 `.bss` 實驗用的變體：在 `kmain` 印 `g_counter`，再把清零迴圈註解掉。**注意 QEMU 的 RAM 開機時全是 0**，要搭配 `-device loader` 往該位址塞垃圾，才看得到差別(教材第 12 節有寫法)。
- [ ] (選)準備一塊 RPi3、一顆 LED 和電阻接在 GPIO21，用來做「燒真機儀式」。
- [ ] 投影 Bootlin Elixir 的 `arch/arm64/kernel/head.S`，第 3 節要用。

## 課堂流程

### 第 1 節(50 分)：開機流程與 MMIO

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–10 | 回顧 | 上週的 `boot.S` 是抄來的。今天請學生對每一行都問「為什麼要有這行」。 |
| 10–25 | 開機流程 | 畫流程圖：GPU 韌體、`config.txt`、`kernel8.img`(檔名裡的 8 代表 64-bit)、`0x80000`。 |
| 25–40 | MMIO | 「對硬體下令 = 寫某個位址」。現場示範 `mmio_write(UART0_DR, 'A')`，再複習上週的 `volatile` 為什麼不能省。 |
| 40–50 | 建骨架 | 全班一起 `mkdir -p myos/{include,kernel,arch/aarch64,drivers}` 並 `git init`，放入 `types.h`、`mmio.h`。 |

### 第 2 節(50 分)：`boot.S` 與 `linker.ld` 逐行精讀

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–20 | `boot.S` | 帶全班逐行讀。重點：`mrs mpidr_el1`、`cbz`、`ldr x0, =_start`(偽指令，常數放 literal pool)、`str xzr`、`1b/2f` 匿名標號。 |
| 20–35 | `linker.ld` | 用 `llvm-nm kernel8.elf \| sort` 現場對照：`_start` 正好在 `0x80000`；`__bss_start`/`__bss_end` 的值就是位址，沒有對應的實體變數。 |
| 35–50 | 學生自己打 | 不准複製貼上，自己打 `boot.S`、`linker.ld`、`kmain.c`、`Makefile`(作業 1-1 在課堂上先開頭)。 |

### 第 3 節(50 分)：跑起來，再故意弄壞

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–15 | `make run` | 目標是全班都印出四行開機訊息。助教處理 Tab/空白、`llvm-objcopy` 找不到之類的問題。 |
| 15–35 | 破壞實驗 | 分三組各弄壞一處，再請別組來診斷：① 拿掉 `mov sp, x0`；② 拿掉 `KEEP(*(.text.boot))`，或把 `boot.o` 放到連結順序後面；③ 清 `.bss` 實驗(要搭配 `-device loader`)。 |
| 35–45 | LLDB/GDB 驗證 | `make debug` → 斷點設在 `_start` → 看 `sp` 在設定前後的變化 → 斷點設在 `kmain`。 |
| 45–50 | 對映 Linux | 投影 `head.S`，請學生找出「讀 mpidr」和 `b start_kernel`。 |

## 作業與驗收

| 作業 | 內容 | 評分 rubric(滿分 10) |
|---|---|---|
| 1-1(必做) | 自己打一遍骨架並 `make run` | 輸出四行 4 分；`git log` 有 commit 2 分；程式風格符合 CONVENTIONS(Tab、大括號)4 分 |
| 1-2(必做) | 證明 `.bss` 清零有效 | 印出 0 得 4 分；做了 `-device loader` 塞垃圾的對照實驗 3 分；能解釋「為什麼 QEMU 上不塞垃圾就看不出差別」3 分 |
| 1-3(必做) | 記憶體佈局圖 | 標出 `_start=0x80000`、`.text/.rodata/.bss`、`__end` 各 2 分；`__end` 是 4K 對齊 2 分 |
| 1-4(挑戰) | 真機 LED 閃爍 | 加分題 +3 |

**批改方式**：學生繳交 `myos/` 後，助教執行 `make test`(或 `tools/qemu-test.sh 學生的.elf 'booted into C'`)自動判斷是否 PASS。

## 常見卡關與助教提示

| 症狀 | 原因 |
|---|---|
| `Makefile:xx: *** missing separator` | recipe 開頭用了空白，要改成 Tab |
| `llvm-objcopy: No such file or directory` | Homebrew 的 llvm 是 keg-only。參考 Makefile 已自動 fallback；學生自己寫的 Makefile 要把 llvm 加進 PATH |
| 完全沒輸出 | `boot.o` 不在最前面、`_start` 不在 `0x80000`。請學生用 `llvm-nm` 確認 |
| `undefined symbol: __bss_start` | `linker.ld` 打錯字 |
| 清 `.bss` 實驗「看不出差別」 | 正常現象，QEMU 的 RAM 一開始就是 0。這正好是本週的教學點：模擬器和真機不一樣 |

## 參考實作對照

```bash
git checkout m01 -- myos    # 取得模組 1 完成時的 myos
cd myos && make test        # [PASS] myos: booted into C successfully!
```

已驗證的事項：

- `_start = 0x80000`、`__end` 為 4K 對齊。
- 開啟 `-Wall -Wextra` 編譯沒有警告。
- 在沒有把 llvm 加進 PATH 的 macOS 上也能建出 `kernel8.img`。
- 選做的 GPIO21 LED 程式碼可以編譯。這段只能在真機驗證，QEMU 不模擬 LED。
