# 教案 — 第 1 週|模組 0:從 C 到作業系統的斷層

> 學生教材:[`modules/00-prelude.md`](../modules/00-prelude.md)
> 參考實作:[`examples/00-prelude/`](https://github.com/VagrantPi/learn-os/tree/main/examples/00-prelude)(`make test` 自動驗證)

## 本週目標

做完這週，學生能：

1. 說出 `.c → .s → .o → .elf` 四個階段，以及每個階段用什麼工具、產生什麼。
2. 用 `llvm-objdump -d`、`llvm-readelf -S` 看一個目的檔，指出 `.text/.data/.bss`。
3. 說明 hosted 和 freestanding 的差別：「沒有 OS 時，`printf` 和 `main` 都不存在」。
4. 在自己的電腦上用 QEMU 跑出 `Hello from bare metal!`。

## 課前準備(授課者)

- [ ] 在 macOS、Linux、WSL 各跑一次 `examples/00-prelude` 的 `make test`，確認三種環境都能 PASS。
- [ ] 準備一份「環境安裝檢查表」投影片(內容取自 `CONVENTIONS.md` 第 2 節)。
- [ ] 預先讓學生在課前安裝 QEMU、clang、lld、llvm。**第一節課大約有 1/3 的時間會花在裝環境**，課前先裝好可以省很多時間。
- [ ] 準備兩台投影：一台放終端機，一台放 LLDB/GDB 的單步畫面。

## 課堂流程

### 第 1 節(50 分)：殘酷的事實 + 編譯四步

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–10 | 開場提問 | 在黑板寫 `printf("Hello\n");`，問：「這一行的字是誰畫到螢幕上的？」收集答案，最後揭曉：是 OS 的 `write` 系統呼叫。這門課就是要寫那個 OS。 |
| 10–20 | 講解 hosted 和 freestanding | 列出「我們即將失去的東西」：`printf`、`malloc`、`main` 自動被呼叫、`.bss` 自動清零。 |
| 20–45 | 現場示範編譯四步 | 用 `hello.c`(`add` 函式)逐步跑 `-E`、`-S`、`-c`、`llvm-objdump -d`。**一定要打開 `hello.s` 一行一行對照 C**。 |
| 45–50 | 小測(口頭) | 「連結這一步在決定什麼？」答案：每個符號放在哪個位址。 |

### 第 2 節(50 分)：段、計算機組織、8 條組語

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–15 | 段(section) | 用 `llvm-readelf -S` 看 `.text/.data/.bss`。加一個 `int big[100000];` 重新編譯，讓學生觀察 `.bss` 變大，但檔案大小幾乎不變，順便帶出「`.bss` 要自己清零」。 |
| 15–30 | CPU 心智模型 | PC、暫存器、記憶體是一條大陣列、開機從固定位址抓指令。 |
| 30–50 | 8 條組語 | 拿第 1 節的 `hello.s` 當例子，讓學生自己找出 `ldr/str/add/ret`。 |

### 第 3 節(50 分)：第一次裸機成功體驗

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–25 | 全班一起跑 | 發 `examples/00-prelude`，請學生先 `make run`、再 `make test`。助教巡堂，處理環境問題(對照教材第 9 節的「常見坑」)。 |
| 25–45 | LLDB/GDB 單步示範 | 授課者投影：`-S -s` 讓 QEMU 停在第一條指令 → 下斷點在 `kmain` → `register read pc sp`。讓學生親眼看到 `sp = 0x80000`。 |
| 45–50 | 預告下週 | 「今天的程式每一行都是抄來的，下週我們要把它拆開，自己重寫。」 |

## 作業與驗收

| 作業 | 內容 | 評分 rubric(滿分 10) |
|---|---|---|
| 0-1(必做) | 跑通 + 200 字說明開機流程 | 截圖 3 分；流程提到「載入 0x80000 → `_start` → 設 sp → `kmain` → 寫 UART」，每項 1.4 分 |
| 0-2(必做) | 在 `kmain.s` 圈出迴圈 | 圈出 `ldrb` 3 分；圈出判 0 和跳躍(`cbz` / `cmp+b.eq` / `subs+cset+tbnz` 都算對)5 分；文字說明 2 分 |
| 0-3(挑戰) | 改成印兩次自己的名字 | 加分題，輸出正確即給 +2 |

## 常見卡關與助教提示

- **macOS 跑出 Mach-O 目的檔、`readelf` 不存在**：要加 `--target=aarch64-elf`，並改用 `llvm-readelf`(Homebrew 的 llvm 是 keg-only，要加 PATH)。
- **找不到 `ld.lld`**：macOS 要另外 `brew install lld`。
- **QEMU 開了一個黑色視窗**：少了 `-display none`。這不算錯，但學生常以為「畫面黑的 = 失敗」。
- **QEMU 關不掉**：用 `-serial stdio` 時要按 `Ctrl-C`；`Ctrl-A X` 只在 `-nographic` 模式下有效。
- **WSL 上 QEMU 很慢**：屬正常現象，這週的範例不受影響。

## 參考實作對照

```bash
cd examples/00-prelude
make test        # 期望輸出:[PASS] Hello from bare metal!
```

`tools/qemu-test.sh` 是整學期共用的自動驗證腳本：它會在背景跑 QEMU、收集 UART 輸出，再比對期望字串。授課者可以用它批改學生作業(把學生的 `kernel8.elf` 換進去跑就行)。
