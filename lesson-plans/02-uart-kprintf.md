# 教案 — 第 3 週|模組 2：UART 與 kprintf

> 學生教材：[`modules/02-uart-kprintf.md`](../modules/02-uart-kprintf.md)
> 參考實作：`myos/` 的 tag `m02`(`git checkout m02 -- myos && cd myos && make test`)

## 本週目標

做完這週，學生能：

1. 說明 UART 的基本運作：TX/RX、baud rate、8N1、FIFO，以及什麼是「輪詢式 I/O」。
2. 照「關閉 → 設定 → 開啟」的順序初始化 PL011，並說出每個暫存器的用途。
3. 定義並實作第一個通用介面 `struct char_device`，用「介面不變、實作可換」說明抽象的價值。
4. 不靠 libc 寫出 `kprintf`(`%c %s %d %u %x %p %ld %lx %%`)，並理解 `va_list`。

## 課前準備(授課者)

- [ ] `git checkout m02 -- myos` 後跑 `make test`，確認 5 項都 PASS(其中一項會自動打字 `abc` 驗證回顯)。
- [ ] 準備「沒有 UART 時除錯有多痛」的示範：故意讓 `kmain` 在半路當掉，學生只能用 LLDB 看暫存器找原因。這是第 1 節的開場。
- [ ] (選)真機組：準備 USB 轉 TTL 序列線，`config.txt` 要有 `enable_uart=1` 和 `init_uart_clock=48000000`。

## 課堂流程

### 第 1 節(50 分)：先體會痛，再認識 UART

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–10 | 痛點示範 | 一支沒有輸出的程式當掉了，全班試著找原因。結論：我們需要「眼睛」。 |
| 10–25 | UART 概念 | TX/RX、baud rate、8N1；PL011 和 mini UART 的差別(為什麼選 PL011)。 |
| 25–40 | 暫存器導覽 | 對照 `DR/FR/IBRD/FBRD/LCRH/CR` 表格，現場算一次 baud 除數：48MHz ÷ (16 × 115200) = 26.04 → IBRD=26，FBRD=round(0.04 × 64)=3。 |
| 40–50 | 學生實作 | 寫 `uart_init/uart_send/uart_recv`，先用模組 1 的方式直接呼叫測試。 |

### 第 2 節(50 分)：第一個通用介面

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–15 | 為什麼要抽象 | 問全班：「以後有了螢幕，`kprintf` 要改幾處？」引出 `struct char_device` 加函式指標。 |
| 15–30 | 實作 | `char_device.h`、`uart_cdev`、`console.c`。順便講 `void *priv` 和 Linux 的 `private_data` 是同一個概念。 |
| 30–50 | 對映 Linux | 在 Elixir 打開 `include/linux/fs.h` 的 `struct file_operations`，請學生找出對應 `putc/getc` 的欄位(`write/read`)。 |

### 第 3 節(50 分)：kprintf

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–15 | `va_list` | 說明為什麼 freestanding 也能用 `<stdarg.h>`：它是編譯器內建的，和 OS 無關。 |
| 15–35 | 實作 kprintf | 重點在 `kput_uint` 的「反序存、再反序印」技巧，以及 `kput_int` 處理負數的方式。 |
| 35–45 | 驗收 | `make run`，看到格式化輸出，再打字確認有回顯。 |
| 45–50 | 討論 INT64_MIN | 為什麼不能寫 `-val`？`kput_int(-9223372036854775807 - 1)` 會怎樣？(答案：有號溢位是未定義行為，所以先轉成無號再從 0 減。) |

## 作業與驗收

| 作業 | 內容 | 評分 rubric(滿分 10) |
|---|---|---|
| 2-1(必做) | 完成 UART + kprintf | `make test` 全部 PASS 6 分；程式風格 2 分；`uart_init` 每一步有註解 2 分 |
| 2-2(必做) | `%b` 和 `%08x` | `%b` 正確 4 分；`%08x` 補零正確 4 分；寬度也能用在 `%d` 上 2 分 |
| 2-3(必做) | `mem_console` | `log_buf` 有內容 5 分；`kprintf.c` 沒有修改(用 `git diff` 驗證)3 分；能用一句話說明介面的價值 2 分 |
| 2-4(挑戰) | 退格鍵 | 加分題 +2。QEMU 的終端機送出的退格是 `0x7F` |

## 常見卡關與助教提示

| 症狀 | 原因 |
|---|---|
| `unknown type name 'int64_t'` | `types.h` 是舊版、少了有號型別。CONVENTIONS 第 5 節已補上 |
| `use of undeclared identifier 'NULL'` | `console.c` 少了 `#include "types.h"` |
| `make test` 回顯那一項 FAIL | 回顯迴圈沒寫，或 `uart_recv` 讀錯暫存器 |
| 換行後游標沒回到行首 | 印 `\n` 前沒補 `\r` |
| 真機上是亂碼 | UART 時脈的問題，`config.txt` 要加 `init_uart_clock=48000000` |
| 想離開 QEMU | `-serial stdio` 模式下要按 Ctrl-C |

## 參考實作對照

```bash
git checkout m02 -- myos && cd myos
make test     # 5 項 PASS:格式化輸出 4 行 + 自動輸入 abc 的回顯
```

本週修正的教材 bug(學生如果拿到舊版教材會遇到)：

1. `types.h` 沒有 `int64_t`，`kprintf.c` 編譯失敗。
2. `console.c` 用到 `NULL`，但沒有 include `types.h`。
3. `kput_int` 原本寫 `-val`，遇到 INT64_MIN 會溢位，改成 `0 - (uint64_t)val`。
