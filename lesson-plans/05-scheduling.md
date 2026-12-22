# 教案 — 第 7、8 週|模組 5：多工與排程

> 學生教材：[`modules/05-scheduling.md`](../modules/05-scheduling.md)
> 參考實作：[`myos/`](https://github.com/VagrantPi/learn-os/tree/main/myos) 的 tag `m05`(`git checkout m05 -- myos && cd myos && make test`)

本模組排兩週：**第 7 週做協作式**(上下文切換本身)，**第 8 週做搶佔式**(計時器強制換人，以及在中斷裡切換的陷阱)。

## 本模組目標

做完兩週，學生能：

1. 說出「一個 task = 一組保存的暫存器 + 一塊堆疊」，並解釋為什麼 `cpu_switch_to` 只需要存 x19 到 x28、fp、sp、lr。
2. 手寫 `cpu_switch_to` 和 `ret_from_fork`，說明新 task 的「第一次」是怎麼開始跑的。
3. 用 `list_head` 串出 run queue，實作 round-robin。
4. 接上 `timer_tick` 做出搶佔式多工，並說明「在中斷裡切換 task」為什麼必須保存 `ELR_EL1/SPSR_EL1`。
5. 親手重現一次競態(作業 5-3)，為模組 6 鋪路。

## 課前準備(授課者)

- [ ] `git checkout m05 -- myos` 後跑 `make test`，確認 5 項都 PASS。
- [ ] 準備「被劫持」的示範(第 8 週第 2 節用)：
  1. 從 `vectors.S` 拿掉保存 ELR/SPSR 的那幾行。
  2. 把 worker C 換成不同的函式(例如無限遞增並定期印出的 `counter_task`)。
  3. 預期：`[A]`、`[B]` 的輸出消失，全部變成 counter 的輸出。
- [ ] 準備作業 5-3 的參考數字：直接 `counter++` 一百萬次的結果是 2000000(沒有競態)；拉長空窗的版本是 1000000。

## 第 7 週：上下文切換(協作式)

### 第 1 節(50 分)：task 是什麼

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–15 | 錯覺 | 單核 CPU 怎麼「同時」跑很多程式？用翻書動畫比喻：切換夠快，看起來就像同時在動。 |
| 15–35 | 呼叫慣例 | caller-saved 和 callee-saved 的差別。用 `llvm-objdump` 看一個 C 函式開頭的 `stp x19, x20`，證明 callee-saved 暫存器是「被呼叫的函式負責保存」。 |
| 35–50 | `struct task` | 為什麼 `cpu_context` 必須放在第一個成員(組語用固定偏移存取)。 |

### 第 2 節(50 分)：`cpu_switch_to`

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–25 | 逐行讀 | 「存 prev，載 next，`ret` 就到了 next 的 lr」。板書畫兩個堆疊和 sp 的跳轉。 |
| 25–40 | `ret_from_fork` | 新 task 沒有「上次停在哪」，所以要假造一份 context：pc 指向 `ret_from_fork`，x19 放函式、x20 放參數。 |
| 40–50 | LLDB 觀察 | 斷點設在 `cpu_switch_to`，用 `register read sp pc` 看切換前後的變化。 |

### 第 3 節(50 分)：協作式跑起來

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–30 | 實作 | 不呼叫 `timer_init`；worker 印完一行就 `schedule()`；**idle 迴圈改成 `while (1) schedule();`**。 |
| 30–40 | 刻意犯錯 | idle 用 `wfi` 會怎樣？(沒有中斷就永遠睡著，worker 一個都跑不起來。) |
| 40–50 | 討論 | 協作式的弱點：只要有一個 task 不讓出 CPU，大家就都卡死。這就是需要搶佔的理由。 |

## 第 8 週：搶佔式

### 第 1 節(50 分)：接上計時器

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–15 | 時間片 | `counter`、`TASK_QUANTUM`；`timer_tick` 每個 tick 扣 1，扣完就 `schedule()`。 |
| 15–35 | 實作 | 在 `timer_isr` 尾端呼叫 `timer_tick()`，拿掉 worker 裡的 `schedule()`，idle 改回 `wfi`。 |
| 35–50 | 驗收 | `make run-icount` 或 `make test`，看到 A、B、C 交錯出現。 |

### 第 2 節(50 分)：在中斷裡切換的陷阱(本週重點)

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–15 | 畫呼叫鏈 | `el1_irq` → `irq_handler` → `timer_isr` → `timer_tick` → `schedule` → `cpu_switch_to`。提問：「A 什麼時候才會走到 `eret`？」 |
| 15–30 | 示範被劫持 | 跑課前準備的版本，全班一起觀察 A、B 消失。請學生推理原因：`ELR_EL1` 是全 CPU 共用的。 |
| 30–45 | 修正 | 在 `kernel_entry/exit` 加上存/還原 ELR、SPSR；`schedule` 改用 `local_irq_save/restore`；`ret_from_fork` 加 `daifclr`。 |
| 45–50 | 學到的事 | 「三個相同的 worker 跑起來正常」不等於正確。測試案例要有差異，才抓得到 bug。 |

### 第 3 節(50 分)：對映 Linux + 競態預告

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–20 | 對映 | Elixir 看 `arch/arm64/kernel/entry.S` 的 `cpu_switch_to`(連名字都一樣)，以及 `kernel_entry` 存 `elr_el1/spsr_el1` 的那幾行。 |
| 20–45 | 作業 5-3 現場做 | 先直接 `counter++`，結果是 2000000(沒出事！)。再拉長空窗，結果是 1000000。讓學生猜為什麼剛好少一半。 |
| 45–50 | 預告模組 6 | 「怎麼保證『讀、改、寫』不被打斷？」 |

## 作業與驗收

| 作業 | 內容 | 評分 rubric(滿分 10) |
|---|---|---|
| 5-1(必做) | 協作式 + 搶佔式 | 協作式交錯 4 分；搶佔式 `make test` PASS 4 分；能說明 ELR/SPSR 為什麼要存 2 分 |
| 5-2(必做) | 優先權 | 高優先權的 task 明顯印得更頻繁 6 分；策略說明 4 分 |
| 5-3(必做) | 製造競態 | 重現結果偏小 5 分；能解釋「直接 `counter++` 為什麼看不到競態」2 分；能解釋「為什麼剛好少一半」3 分 |
| 5-4(挑戰) | `task_sleep` | 加分題：睡眠期間不佔 CPU，時間到自動回到 run queue |

## 常見卡關與助教提示

| 症狀 | 原因 |
|---|---|
| A、B 的輸出消失，全在跑別的函式 | `kernel_entry` 沒存 ELR/SPSR(舊版教材是這樣) |
| 新 task 跑起來後就再也不被搶佔 | `ret_from_fork` 沒打開中斷 |
| 協作式版本什麼都沒印 | idle 還在 `wfi` |
| 第一次切到新 task 就當機 | context 的 pc、sp、x19、x20 沒設好；sp 要設成 `stack + PAGE_SIZE` |
| 輸出偶爾半行交錯，例如 `[A] i=[B] i=...` | 兩個 task 的 `kprintf` 被搶佔而交錯。這是模組 6 要處理的競態，不是排程器壞了 |
| `make run` 跑得很慢、很久才換人 | macOS QEMU 的計時延遲，改用 `make run-icount` |

## 參考實作對照

```bash
git checkout m05 -- myos && cd myos
make test          # 5 項 PASS:A、B、C 都推進到 i=200000000
make run-icount    # 看交錯輸出
```

本模組修正的教材問題：

1. **`kernel_entry/exit` 沒存 ELR/SPSR**：搶佔後 task 會跳到別人的 PC。原教材的三個相同 worker 剛好掩蓋了這個 bug，換成不同函式就會現形。
2. `schedule()` 在中斷處理途中無條件打開中斷，改成 `local_irq_save/restore`；`ret_from_fork` 改為自己打開中斷。
3. 協作式版本的 idle 必須 `while (1) schedule();`，用 `wfi` 不會動(實測)。
4. 作業 5-3 照原寫法看不到競態(實測 2000000)，改成拉長空窗的版本(實測 1000000)。
5. `kmain.c` 少了 include。
