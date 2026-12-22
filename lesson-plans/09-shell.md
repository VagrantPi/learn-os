# 教案 — 第 14 週|模組 9：整合：核心 Shell

> 學生教材：[`modules/09-shell.md`](../modules/09-shell.md)
> 參考實作：[`myos/`](https://github.com/VagrantPi/learn-os/tree/main/myos) 的 tag `m09`(`git checkout m09 -- myos && cd myos && make test`)

這一週沒有新的硬核觀念，重點是**整合**：把 UART、記憶體、排程、檔案系統串成一個能打指令的 shell。也是最適合讓學生「展示成果」的一週。

## 本模組目標

上完這週，學生能：

1. 寫出 shell 的主迴圈：讀一行 → 切成 argv → 查表分派。
2. 替各子系統補上「自我報告」的查詢函式(`page_free_count`、`sched_dump`、`timer_jiffies`)，並用指令觸發它們。
3. 說明 shell 本身是一個被排程的 task，以及忙等的 `getc` 為什麼不會卡住整台機器。
4. 說出核心內 shell 和 bash 的差別，並對應到 Linux 的 `execve`。

## 課前準備(授課者)

- [ ] `git checkout m09 -- myos` 後跑 `make test`，確認 11 項都 PASS(測試會自動從序列埠打字，包含退格鍵)。
- [ ] 兩種模式下的 `uptime` 都和牆上時鐘對不上，先想好怎麼解釋：`make run-icount` 的虛擬時間跑得比真實時間快；macOS 上的 `make run` 又因為模組 4 提過的計時器延遲而偏慢(實測開機約 3 秒時只有 55 ticks)。這正好可以回扣模組 4：「tick 數 ≠ 真實時間，要看計時器是怎麼被模擬的」。
- [ ] 準備兩個「舊版教材」的坑(第 2 節用)：`help` 用 `%-8s` 對齊、`timer_isr` 還在印 `tick!`。

## 第 1 節(50 分)：shell 的骨架

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–10 | shell 是什麼 | 板書四行的 while 迴圈。強調它只是「把文字翻譯成函式呼叫」。 |
| 10–30 | `read_line` | echo、退格(`\b \b` 為什麼要三個字元)、`len > 0` 邊界。 |
| 30–50 | `parse` + `streq` | 在 line 上原地把空白改成 `\0`，argv 指向原字串裡的位置。沒有 `malloc`、沒有複製。 |

## 第 2 節(50 分)：指令表與子系統整合

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–10 | 第四次遇到函式指標表 | `struct command` 對照 `syscall_table`、`file_ops`、`char_device`。 |
| 10–35 | 補查詢函式 | `page_free_count`(模組 3)、`sched_dump`(模組 5，為什麼要關中斷再走訪)、`cat` 改用模組 8 的 VFS。 |
| 35–50 | 兩個坑 | 示範 `help` 印出 `%-8s` 和 `tick!` 切斷輸入。讓學生自己找原因並修好。 |

## 第 3 節(50 分)：展示 + 對映 Linux

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–10 | 多工觀察 | `ps` 看到 shell 和 `bg_worker` 兩個 task。提問：「getc 一直忙等，為什麼 bg_worker 還跑得動？」(答：計時器搶佔。) |
| 10–35 | 成果展示 | 每組 2 分鐘，展示自己加的指令(作業 9-2)。 |
| 35–50 | 對映 Linux | bash 是 EL0 程式；`run` + ELF 載入就是 `execve`。Elixir 看 `fs/binfmt_elf.c` 的 `load_elf_binary`、`init/main.c` 的 `run_init_process`。 |

## 作業與驗收

| 作業 | 內容 | 評分 rubric(滿分 10) |
|---|---|---|
| 9-1(必做) | 完成 shell | 7 個指令都正確 7 分；退格、空白、未知指令處理正確 3 分 |
| 9-2(必做) | 兩個自己的指令 | 每個指令可用且在 `help` 列出各 4 分；其中一個會用到之前模組的子系統 2 分 |
| 9-3(挑戰) | `run` + ELF 載入 | 加分題：`run hello.elf` 印出 EL0 程式的輸出 |
| 9-4(挑戰) | 命令歷史 | 加分題：上鍵叫回上一筆指令 |

## 常見卡關與助教提示

| 症狀 | 原因 |
|---|---|
| 指令打到一半被 `tick! jiffies=...` 切斷 | 模組 4 的 tick 輸出沒拿掉 |
| `help` 出現 `%-8s` | `kprintf` 不支援寬度 |
| 連結錯誤 `page_free_count` / `sched_dump` / `streq` | 這些要自己補；舊版教材只有宣告 |
| `cat` 找不到檔案 | 模組 8 的 8.3 檔名轉換沒處理小寫 |
| 退格把提示符也刪了 | 沒檢查 `len > 0` |
| `ps` 可能偶爾當機或印出怪東西 | 走訪 run queue 時沒關中斷，途中被搶佔，串列被排程器改掉 |
| `uptime` 和真實時間對不上 | `make run-icount` 偏快；macOS 的 `make run` 因計時器延遲偏慢。真機才會準 |

## 參考實作對照

```bash
git checkout m09 -- myos && cd myos
make test     # 11 項 PASS(自動打字:help/ls/cat/meminfo/uptime/ps/echo/未知指令/退格)
make run      # 自己互動,Ctrl-C 結束
```

本模組修正的教材問題：

1. 舊版用到 `page_free_count`、`sched_dump`、`fat32_read_file`、`streq`，但前面的模組都沒有，連結會失敗。已補上前三個的對應實作(`cat` 改用模組 8 的 VFS)和 `streq`。
2. `help` 用 `%-8s`，但我們的 `kprintf` 不支援寬度，會原樣印出 `%-8s`。改成自己補空白。
3. 模組 4 的 `tick!` 輸出會打斷 shell 的輸入，已拿掉並在教材說明。
4. 驗收範例的 `ls` 格式與檔案大小改成實際輸出。
5. 新增 `make test` 的自動打字驗證(含退格鍵)。
