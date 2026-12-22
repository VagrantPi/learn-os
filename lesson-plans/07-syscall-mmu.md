# 教案 — 第 10、11 週|模組 7：使用者/核心分離、系統呼叫與 MMU

> 學生教材：[`modules/07-syscall-mmu.md`](../modules/07-syscall-mmu.md)
> 參考實作：[`myos/`](https://github.com/VagrantPi/learn-os/tree/main/myos) 的 tag `m07`(`git checkout m07 -- myos && cd myos && make test`)

這是全課最抽象的一關，排兩週：**第 10 週把 MMU 打開**(只做恆等映射，核心照常運作)，**第 11 週做 EL0 與系統呼叫**(保護牆真正立起來)。

## 本模組目標

做完兩週，學生能：

1. 說出使用者/核心分離的兩道牆：特權等級(EL0/EL1)和位址空間(頁表權限)。
2. 解釋 VA → PA 的多層查表，以及 `TCR_EL1.T0SZ` 怎麼決定「從哪一層開始查」。
3. 寫出恆等映射頁表並開啟 MMU，說明為什麼週邊要用 device 屬性、為什麼 `0x40000000` 也要映射。
4. 分清楚 AP(資料存取)和 UXN/PXN(執行權限)。
5. 用 `eret` 降到 EL0，用 `svc` 做系統呼叫，並對照 Linux 的 `el0_svc` → `invoke_syscall` → `sys_write`。

## 課前準備(授課者)

- [ ] `git checkout m07 -- myos` 後跑 `make test`，確認 6 項都 PASS。
- [ ] 準備三個「壞掉的版本」做示範(每個都是改 `kernel/mmu.c` 一行，改完要 `make clean`)：
  1. **舊版教材**：T0SZ=16 配 L1 表，而且沒有 `l1_table[1]`。預期現象：能印字，但 `timer:` 之後再也沒有 `tick!`。
  2. **只拿掉 `l1_table[1]`**。預期現象：`EC=0x25 FAR=0x40000040` 當機。
  3. **使用者程式碼頁加上 `PT_UXN`**。預期現象：兩個使用者程式都 `EC=0x20`(指令 abort)被殺。
- [ ] 注意：示範時改完一律 `make clean` 再編。Makefile 不追蹤標頭檔，複製整個目錄也可能讓 `.o` 比 `.c` 新，結果跑到舊程式(備課時真的踩過)。
- [ ] 打開 Bootlin Elixir 的 `arch/arm64/kernel/entry.S`、`arch/arm64/kernel/syscall.c`、`fs/read_write.c`。

## 第 10 週：MMU

### 第 1 節(50 分)：為什麼需要虛擬記憶體

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–15 | 問題 | 到目前為止，任何 task 都能寫 UART、改別人的堆疊、改核心的資料。請學生舉出一個「一個 task 寫壞就整台當掉」的例子。 |
| 15–35 | 翻譯 | VA → PA，兩個程式用同一個 VA 對到不同 PA。頁表每一格除了位址還有權限位元。 |
| 35–50 | 多層查表 | 在黑板上拆一個 39-bit VA：L1 索引 9 bits、L2 9 bits、L3 9 bits、offset 12 bits。說明 T0SZ=16 和 T0SZ=25 的差別：從 L0 開始查還是從 L1 開始查。 |

### 第 2 節(50 分)：寫頁表、開 MMU

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–10 | 位址地圖 | 畫出 RAM、`0x3F000000` 週邊、`0x40000000` 本地週邊三塊，問學生：「模組 4 的計時器寫的是哪一塊？」 |
| 10–40 | 實作 | 寫 `mmu.c`：L1 → L2 → L3、MAIR、TCR、TTBR0、SCTLR.M。先只求恆等映射。 |
| 40–50 | 驗收 | `make run-icount`：`mmu: enabled (SCTLR_EL1.M=1)`，且 `tick!` 持續出現。 |

### 第 3 節(50 分)：「能印字」不代表設對了

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–20 | 示範壞版本 1 | 舊版教材能印字但沒有 tick。讓學生分組推理原因，提示：「MMU 用 T0SZ 判斷從哪層開始，TTBR0 裡放的是哪一層？」 |
| 20–35 | 示範壞版本 2 | `EC=0x25 FAR=0x40000040`。教學生用模組 4 印的 ESR/FAR 定位：FAR 就是出事的位址。 |
| 35–50 | 權限位元 | AP[1]、AP[2]、PXN、UXN 的表。示範壞版本 3，引出「AP 管資料、UXN 管執行」。 |

## 第 11 週：EL0 與系統呼叫

### 第 1 節(50 分)：降到 EL0

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–15 | `eret` 的另一個用途 | 模組 4 用 `eret` 從 EL3/EL2 降到 EL1；現在同一招再降到 EL0：設好 ELR、SPSR=0、SP_EL0。 |
| 15–35 | 使用者區 | 解釋 `linker.ld` 的 `.user.*` 和 `section` 屬性，`page_attr` 怎麼只把這一區開放給 EL0。 |
| 35–50 | trap frame 加 SP_EL0 | 為什麼使用者 task 被搶佔時 SP_EL0 也要存？(提示：模組 5 的 ELR 被別人覆蓋是同一類問題。) |

### 第 2 節(50 分)：系統呼叫

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–15 | 路徑 | `svc #0` → `+0x400` Lower EL Sync → 讀 ESR 的 EC(0x15)→ `syscall_table[x8]` → 回傳值寫回 trap frame 的 x0 → `eret`。 |
| 15–40 | 實作 | 學生自己算 trap frame 偏移(作業 7-2)：x0 `+0`、x1 `+8`、x2 `+16`、x8 `+64`。 |
| 40–50 | 驗收 | `make test` 6 項 PASS：`hello from EL0 via syscall!`、`user fault: EC=0x24 ... FAR=0x3f201000`、`kernel: still alive after user fault`。 |

### 第 3 節(50 分)：對照 Linux

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–30 | 作業 7-3 現場開始 | Elixir 依序追 `el0_svc` → `invoke_syscall` → `sys_call_table` → `SYSCALL_DEFINE3(write, ...)`，和自己的三層並排。 |
| 30–40 | 安全討論 | 我們的 `sys_write` 直接相信使用者給的指標。請學生設計一個攻擊：讓 `user_hello` 把核心的某個變數印出來。再介紹 `copy_from_user`。 |
| 40–50 | 預告模組 8 | `sys_write` 現在只會寫 UART；如果 fd 是一個檔案呢？→ VFS。 |

## 作業與驗收

| 作業 | 內容 | 評分 rubric(滿分 10) |
|---|---|---|
| 7-1(必做) | MMU 恆等映射 | 開 MMU 後 UART、tick 都正常 6 分；說明 device 屬性和 `0x40000000` 2 分；說明 T0SZ 與起始層 2 分 |
| 7-2(必做) | syscall 全通 | 自己算出 trap frame 偏移，`make test` PASS 6 分；說明 EC=0x15 與 EC=0x24 的差別 2 分；說明為什麼 `sys_exit` 不能 `schedule()` 後返回 2 分 |
| 7-3(必做) | 對照 Linux write 路徑 | 三層對應正確 7 分；標出 trap frame ↔ `struct pt_regs` 3 分 |
| 7-4(挑戰) | `sys_getpid` | 加分題：EL0 程式印出自己的 pid |
| 7-5(挑戰) | 獨立位址空間 | 加分題：兩個使用者程式用同一 VA 互不干擾，越權存取被擋 |

## 常見卡關與助教提示

| 症狀 | 原因 |
|---|---|
| 開 MMU 後能印字但沒有 tick | T0SZ 和 TTBR0 層級不一致，或 `0x40000000` 沒映射(舊版教材就是這樣) |
| `EC=0x25 FAR=0x40000040` | 本地週邊沒映射 |
| 一 `eret` 就 `EC=0x20` | 使用者程式碼頁有 UXN，或函式沒放進 `.user.text` |
| 改了程式結果沒變 | Makefile 不追蹤標頭檔，複製目錄也可能讓 `.o` 比 `.c` 新；`make clean` 再編 |
| `sys_exit` 後當機 | 用 `schedule()` 而不是 `task_exit()`：task 會被排回來，從使用者函式尾端掉出去 |
| syscall 參數是亂碼 | trap frame 偏移算錯；用 `x/8gx $sp`(LLDB：`memory read -fx -s8 -c8 $sp`)對照 |

## 參考實作對照

```bash
git checkout m07 -- myos && cd myos
make test          # 6 項 PASS
make run-icount    # 看完整輸出
```

本模組修正的教材問題：

1. **舊版 MMU 程式開啟後計時器就不再 tick**：T0SZ=16(從 L0 開始)卻把 L1 表放進 TTBR0，而且沒有映射 `0x40000000`。因為湊巧能印字，看起來像成功(實測)。
2. 舊版用 2MB 大塊映射整個 0~1GB，核心與使用者程式在同一個 2MB 裡，無法分別給權限：不開放給 EL0，使用者堆疊就不能用；開放的話，核心也跟著曝露。而且舊版核心頁沒設 UXN，EL0 可以直接執行核心程式碼。已改為第一個 2MB 用 L3 表細切，並用 `linker.ld` 獨立出使用者區。
3. `el0_sync` 原本只是示意(偏移是錯的)，已改成依 trap frame 佈局的正確版本；trap frame 加存 `SP_EL0`。
4. `sys_exit` 原本呼叫 `schedule()`，task 會再被排回來並從函式尾端掉出去，已改為 `task_exit()`。
5. 新增「使用者程式越權存取 → 只殺該 task」的 `el0_fault`，讓第 8 節的保護驗證真的能觀察到(`EC=0x24 FAR=0x3f201000`)。
