# 教案 — 第 5、6 週|模組 4：例外、中斷與計時器

> 學生教材：[`modules/04-exceptions-irq-timer.md`](../modules/04-exceptions-irq-timer.md)
> 參考實作：[`myos/`](https://github.com/VagrantPi/learn-os/tree/main/myos) 的 tag `m04`(`git checkout m04 -- myos && cd myos && make test`)

這是全課最難的模組之一，排兩週：**第 5 週講「例外」**(EL、降級、向量表、同步例外)，**第 6 週講「中斷」**(irq_chip、計時器、里程碑 X)。

## 本模組目標

做完兩週，學生能：

1. 說出 EL0 到 EL3 各自是誰在用，並解釋「為什麼開機後要用 `eret` 降到 EL1」。
2. 寫出 16 入口的向量表，說明 `.align 7` 和 `.align 11` 的意義。
3. 讀 `ESR_EL1` 的 EC 欄位，判斷例外類別；用 `ELR_EL1` 找到出事的那條指令。
4. 用 `irq_chip` 加 `request_irq` 讓計時器每秒觸發 100 次，系統有了心跳。
5. 在 QEMU 開機真 Linux，從開機訊息裡找出和自己核心對應的機制。

## 課前準備(授課者)

- [ ] `git checkout m04 -- myos` 後跑 `make test`，確認 5 項都 PASS(用 `-icount shift=auto,sleep=off` 精準計時)。
- [ ] **先在自己的機器上跑一次 `make run`，看 tick 的速度**。macOS + QEMU 11 實測：100Hz 只剩約 12Hz(QEMU 喚醒計時器有大約 80ms 延遲)。如果你的環境也這樣，上課時改用 `make run-icount` 示範。
- [ ] 預先下載里程碑 X 要用的 `kernel8.img`(約 10MB)和 `bcm2710-rpi-3-b.dtb`，放到課程共用空間，避免 40 個人同時下載。
- [ ] 準備 `brk #0x42` 示範：放在 `timer_init` 前面，預期輸出是 `ESR=0xf2000042 (EC=0x3c) ELR=<brk 位址>`。

## 第 5 週：例外

### 第 1 節(50 分)：EL 和降級

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–10 | 痛點 | 模組 2 的輪詢回顯：CPU 一直卡在等鍵盤，什麼別的事都不能做。 |
| 10–25 | EL 模型 | EL0 到 EL3 和四類例外。**現場印出 `CurrentEL`**：在 QEMU 上會看到 EL3，讓學生自己發現「我們根本不在 EL1」。 |
| 25–45 | 降到 EL1 | 逐行讀 6.0 節：`HCR_EL2.RW`、`SCR_EL3`、`SPSR=0x3c5`、`ELR`、`eret`。重點是「降級只能靠 eret」。 |
| 45–50 | 驗證 | 改完 `boot.S`，再印一次 `CurrentEL`，應該是 EL1。 |

### 第 2 節(50 分)：向量表

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–15 | 16 個入口 | 4 組乘 4 類，板書畫出 `VBAR_EL1 + 0x280` 這類位址，說明為什麼核心自己的 IRQ 走 0x280。 |
| 15–35 | `kernel_entry/exit` | 保存現場的概念：「被打斷的人醒來時，不能發現有人動過他的東西」。 |
| 35–50 | 學生實作 | 寫 `vectors.S`，再到 `boot.S` 設定 `VBAR_EL1`。 |

### 第 3 節(50 分)：同步例外實驗

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–20 | `brk` 實驗 | 放一行 `asm volatile("brk #0x42")`，看 `unhandled exception` 印出 EC=0x3c。再用 `llvm-objdump -d` 確認 ELR 正是那條 brk 的位址。 |
| 20–35 | 換一種例外 | 把 `brk` 換成 `udf #0`(未定義指令)，實測會印出 `ESR=0x2000000 (EC=0x0)`。讓學生對照 ARM 手冊的 EC 表，看出不同錯誤有不同的 EC。注意：MMU 還沒開，QEMU 存取不存在的位址通常**不會**出錯，所以這週先不示範 data abort。 |
| 35–50 | 對映 Linux | 在 Elixir 看 `arch/arm64/kernel/entry.S`，找出 `kernel_entry`/`kernel_exit` 巨集，連名字都一樣。 |

## 第 6 週：中斷與計時器

### 第 1 節(50 分)：irq_chip 和 request_irq

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–20 | 抽象 | `struct irq_chip` 加 `request_irq` 和 Linux 同名。強調「中斷控制器換了，驅動程式不用改」。 |
| 20–50 | 實作 | 寫 `irq.h`、`irq.c`。`local_irq_enable` 用到 `msr daifclr, #2`，順便解釋 DAIF 四個位元各代表什麼。 |

### 第 2 節(50 分)：Generic Timer

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–15 | 計時器原理 | `cntfrq`(62.5MHz)、`tval` 倒數、到期設 ISTATUS、經過 local intc 路由到 core0。 |
| 15–25 | CNTP 和 CNTV | 說明本教材為什麼用 CNTV：實測 CNTP 在這套流程下不會觸發。這是「讀規格加實測驗證」的好例子。 |
| 25–45 | 驗收 | `make run` 看 tick(macOS 可能偏慢)，再跑 `make test`。 |
| 45–50 | 心跳的意義 | 預告模組 5：有了計時器中斷，才能做「時間到了，強制換人執行」。 |

### 第 3 節(50 分)：★ 里程碑 X

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–25 | 開機真 Linux | 照教材第 12 節的方式 A。全班都看到 `arch_timer: ... 62.50MHz` 和 `Kernel panic ... root fs`(預期結果)。 |
| 25–45 | 對照討論 | 分組找三處對應：`62.50MHz` 對應我們的 `cntfrq`；`started at EL2` 對應我們的降級；`4 CPUs` 對應我們讓 3 顆核心 `wfe`。 |
| 45–50 | 作業說明 | 4-2 秒錶、4-3 UART 中斷化、4-4 對照心得。 |

## 作業與驗收

| 作業 | 內容 | 評分 rubric(滿分 10) |
|---|---|---|
| 4-1(必做) | 中斷加計時器 | `make test` 5 項 PASS 6 分；能在 LLDB/GDB 的 `irq_handler` 停下並解釋 trap frame 2 分；`brk` 實驗截圖 2 分 |
| 4-2(必做) | 秒錶 | 每 100 tick 印 `uptime = N sec` 6 分；說明為什麼 macOS 上用 `make run` 秒數會比真實時間慢 4 分 |
| 4-3(必做) | UART 中斷化 | 主迴圈只有 `wfi` 3 分；打字能即時印出 5 分；有開 RTIM 2 分(參考解已在 QEMU 驗證：IRQ 57、ENABLE_IRQS_2 bit25、CORE0_IRQ_SOURCE bit8) |
| 4-4(必做) | 對照真 Linux | 擷取 log 3 分；三處對應各 2 分；文字流暢 1 分 |

## 常見卡關與助教提示

| 症狀 | 原因 |
|---|---|
| 完全沒有 tick、印 `CurrentEL` 是 3 | 沒有降到 EL1(舊版教材沒有 6.0 節) |
| 改用 CNTP 之後 `ISTATUS` 永遠是 0 | 改回 CNTV(路由要用 bit3) |
| tick 很慢 | QEMU 在 macOS 上的喚醒延遲。用 `make run-icount` |
| 一開中斷就印 `unhandled exception` | 看 EC：0x3c 是 brk(實測)、0x00 是未定義指令(實測 `udf #0`；跳到垃圾位址常常也是這個)、0x25 是 data abort |
| `kmain.c` 編譯錯誤，說 `uart_pl011_init` 未宣告 | 漏了 include(教材範例已補上) |
| UART 中斷只在打很多字之後才觸發 | 只開了 RXIM，沒開 RTIM(真機開了 FIFO 時會這樣) |

## 參考實作對照

```bash
git checkout m04 -- myos && cd myos
make test          # 5 項 PASS(精準計時模式)
make run           # 真實時間;macOS 上 tick 可能偏慢
make run-icount    # tick 間隔精準(虛擬時間跑得比真實時間快)
```

本模組在實作時發現並修正的教材問題(**這是全課到目前為止最嚴重的一批**)：

1. QEMU raspi3b 從 **EL3** 開機，真機從 EL2 開機，教材卻假設已經在 EL1。照原文完全不會有中斷。已新增 6.0 節「降到 EL1」。
2. 用 CNTP 時計時器不觸發，改用 CNTV。
3. `kmain.c` 少了 include。
4. QEMU 在 macOS 上的計時延遲：新增 `ICOUNT` 模式，`make test` 改用它。
5. 新增 `unhandled_exception` 印出 ESR/ELR/FAR，並附上 `brk` 驗證法。
6. 里程碑 X 補上可直接執行的下載與開機指令，以及實測 log。
7. 作業 4-3 補上 GPU 中斷控制器的實際位址和位元。
