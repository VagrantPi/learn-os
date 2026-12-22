# 教案 — 第 16 週|模組 11：Contributor 工作流 + Rust for Linux 淺嚐

> 學生教材：[`modules/11-contributor.md`](../modules/11-contributor.md)
> 驗證工具：[`tools/patch-demo.sh`](https://github.com/VagrantPi/learn-os/tree/main/tools)(本機演練 patch 流程)、[`tools/lkm-rust/run.sh`](https://github.com/VagrantPi/learn-os/tree/main/tools/lkm-rust)(編譯並載入 Rust 模組)
> Rust 範例：[`examples/11-rust-hello/`](https://github.com/VagrantPi/learn-os/tree/main/examples/11-rust-hello)

最後一週不寫自己的 OS，而是把「看得懂」變成「能貢獻」。本模組沒有 `myos/` 的程式碼；參考實作是兩支可以實際跑的驗證腳本，以及一個實測可載入的 Rust 核心模組。

畢業成就(送出真實的 patch 或 PR)需要等維護者回應，時間不在課堂掌控內。建議**第 14 週就公告**，讓學生提早挑專案，第 16 週驗收「已送出 + 第一輪 review」即可。

## 本模組目標

上完這週，學生能：

1. 用 Elixir、`git log`、`git blame` 在陌生的大型原始碼裡定位，並從 `write()` 追到 PL011 驅動。
2. 寫出符合 kernel 慣例的 commit(一件事、祈使句標題、說明為什麼、`Signed-off-by`)。
3. 走一次 Linux 的 patch 流程：`format-patch` → `checkpatch.pl` → `get_maintainer.pl`，並分辨它和 GitHub PR 流程的差別。
4. 編譯並載入一個 Rust 核心模組，說出它和模組 6 的 C 模組怎麼對應。

## 課前準備(授課者)

- [ ] 在自己的電腦跑一次 `tools/patch-demo.sh`(需要網路，約 30MB)。確認 checkpatch 顯示 `0 errors, 0 warnings`，get_maintainer 列出 PL011 / TTY 的維護者。
- [ ] 跑一次 `tools/lkm-rust/run.sh`。第一次會下載 Ubuntu 套件，需要幾分鐘，**務必課前先跑**，讓 Docker 映像與套件快取好。
- [ ] 確認學生的 Docker 能跑 amd64 容器(Apple Silicon 用 OrbStack 或 Docker Desktop 的 Rosetta 模式)。
- [ ] 準備投影：模組 6 的 `hello.c` 和 `myos_rust_hello.rs` 並排。
- [ ] 整理學生的畢業成就進度表(挑了哪個專案、做到哪一步)。

## 第 1 節(50 分)：讀大型原始碼 + 收束全學期

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–10 | 心態 | Linux 三千多萬行，沒人讀完。高手的技能是「快速定位、只讀相關的一小塊」。 |
| 10–35 | 全班追呼叫鏈 | 用 Elixir 從 `SYSCALL_DEFINE3(write, ...)` 追到 `vfs_write`，再到 tty，最後到 `drivers/tty/serial/amba-pl011.c`。每一層都請學生說出「這對應我的哪個模組」。 |
| 35–50 | `git log` / `git blame` | 對 `amba-pl011.c` 下 `git log --oneline` 和 `git blame`，挑一個 commit 讀它的訊息：它怎麼解釋「為什麼」？ |

## 第 2 節(50 分)：patch 流程演練

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–10 | 好的 commit | 標題格式 `子系統: 做了什麼`；本文解釋為什麼；`Signed-off-by` 是 DCO。 |
| 10–30 | 跑 `tools/patch-demo.sh` | 逐步講解腳本：稀疏 clone、開分支、`commit -s`、`format-patch`、`checkpatch`、`get_maintainer`。 |
| 30–40 | 故意做錯 | 把 commit 改成沒有 `-s`、訊息只寫 `fixed stuff`，重跑 checkpatch，看到 `ERROR: Missing Signed-off-by`。 |
| 40–50 | 兩種流程對照 | mailing list(email + review 回信)和 GitHub PR(fork + 網頁 review)。強調：演練的 patch **不要真的寄出**，只為練習而寄的 patch 會浪費維護者的時間。 |

## 第 3 節(50 分)：Rust for Linux + 畢業成就

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–20 | 並排對照 | `module_init` ↔ `impl kernel::Module::init`；`module_exit` ↔ `Drop`；`pr_info` ↔ `pr_info!`。Rust 為什麼能在編譯期擋掉 use-after-free 與資料競爭。 |
| 20–35 | 現場跑 `tools/lkm-rust/run.sh` | 看到 `myos_rust_hello: myos-rust: loaded!`。講解三個實測的坑：只有 amd64 的 Ubuntu 核心開了 `CONFIG_RUST`、rustc 必須是建核心的那一份、`//!` 文件註解。 |
| 35–50 | 畢業成就驗收 | 各組報告：專案、改了什麼、送出的連結、收到的第一則 review。尚未收到回應的，說明下一步。 |

## 作業與驗收

| 作業 | 內容 | 評分 rubric(滿分 10) |
|---|---|---|
| 呼叫鏈對照(必做) | 從 `write()` 追到 `amba-pl011.c` | 每一層都標出 Linux 檔名與函式 6 分；對應到自己的模組 4 分 |
| patch 演練(必做) | 跑 `tools/patch-demo.sh` 並故意做錯一次 | 正確版 checkpatch 0 errors 5 分；錯誤版能解釋每一則訊息 5 分 |
| Rust 模組(必做) | 編譯並載入 `myos_rust_hello` | `dmesg` 有載入與卸載訊息 6 分；寫出和 C 模組的對應 4 分 |
| ★ 畢業成就(必做) | 送出真實的 patch 或 PR | 已送出且附連結 6 分；附上第一則 review 與自己的回應 4 分 |

## 常見卡關與助教提示

| 症狀 | 原因 |
|---|---|
| `checkpatch.pl` 說 `Must be run from the top-level dir. of a kernel tree` | 不在核心根目錄，或稀疏 checkout 缺了 `arch/`、`include/` 等目錄(補空目錄即可，腳本已處理) |
| `git log drivers/tty/serial/pl011.c` 沒有輸出 | 檔名是 `amba-pl011.c`(舊版教材寫錯) |
| Rust 模組 `E0514 ... incompatible version of rustc` | 用了 rustup 的 rustc；要用建核心的那一份(Ubuntu 的 `rustc` 套件) |
| `unable to locate package linux-lib-rust-...` | 在 arm64 容器裡找；只有 amd64 有 |
| `module!` 巨集報 `author` 錯誤 | 核心版本較新，改成 `authors: ["..."]`；以該版本的 `samples/rust/` 為準 |
| 畢業成就遲遲沒有回應 | 正常現象。先確認寄對人(`get_maintainer`)、格式正確，等一到兩週再禮貌地 ping |

## 參考實作對照

```bash
tools/patch-demo.sh          # patch 流程演練(不會寄出)
tools/lkm-rust/run.sh        # 編譯 + 在 QEMU x86_64 載入 Rust 模組
```

本模組修正的教材問題：

1. `git log drivers/tty/serial/pl011.c` 的路徑錯誤，PL011 驅動的檔名是 `amba-pl011.c`。
2. Rust 範例原本標註「概念示意」，未實際驗證。已在 Ubuntu 24.04 的 Linux 6.8 上實測可編譯、可載入，並補上三個建置條件(amd64 核心、相同的 rustc、`//!` 文件註解)與新版 `authors` 的差異。
3. 補上 `checkpatch.pl`、`get_maintainer.pl` 必須在核心根目錄執行的說明，並附上實測輸出與「沒有 Signed-off-by 會被擋」的例子。
4. 「開發者origin證明」改為正確名稱 DCO(Developer Certificate of Origin)。
5. 新增 `tools/patch-demo.sh` 與 `tools/lkm-rust/`，讓兩個流程都能一鍵重現。
