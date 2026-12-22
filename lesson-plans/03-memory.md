# 教案 — 第 4 週|模組 3：記憶體管理與 list_head

> 學生教材：[`modules/03-memory.md`](../modules/03-memory.md)
> 參考實作：[`myos/`](https://github.com/VagrantPi/learn-os/tree/main/myos) 的 tag `m03`(`git checkout m03 -- myos && cd myos && make test`)

## 本週目標

做完這週，學生能：

1. 畫出 RPi3 的實體記憶體佈局，指出 `__end`、可用 RAM、GPU 保留區、`PBASE` 週邊區各在哪裡。
2. 說明 bump allocator 的優點(簡單)和致命缺點(不能釋放)。
3. **熟練 `list_head` 和 `container_of`**。這是本週最重要的投資，後面每個模組都會用到。
4. 實作頁框配置器和帶標頭的 `kmalloc/kfree`，並能說出它的碎片化缺陷。

## 課前準備(授課者)

- [ ] `git checkout m03 -- myos` 後跑 `make test`，確認 6 項都 PASS(其中一項檢查回傳位址是否 16-byte 對齊)。
- [ ] 準備一張 `container_of` 的動畫或板書：外層 struct、成員位址、減掉 offsetof。
- [ ] 準備作業 3-3 的「只配置不釋放」實驗程式碼(教材第 13 節)。參考數字：未切割 241535 次，加了切割的參考解 15455892 次(約 64 倍)。後者在 QEMU 上要跑 1~2 分鐘，課堂示範時要先講好。

## 課堂流程

### 第 1 節(50 分)：記憶體從哪裡來

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–10 | 動機 | 「`kprintf` 有了，但要存一個長度不固定的字串，放哪裡？」 |
| 10–25 | 實體佈局 | 板書畫 0 到 0x40000000。強調 `0x3F000000` 以上是**週邊暫存器，不是 RAM**。 |
| 25–40 | bump allocator | 用 10 行程式碼示範，再請學生找出它的缺點(不能 free)。順帶介紹 Linux 開機早期用的 memblock 也是類似概念。 |
| 40–50 | 練習 | 用 `llvm-nm kernel8.elf \| grep __end` 找出 heap 的起點。 |

### 第 2 節(50 分)：list_head 與 container_of(本週重點)

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–15 | 侵入式和一般串列的差別 | 對照「串列節點裡放資料指標」和「資料結構裡放串列節點」。後者不用額外配置記憶體，同一筆資料也能同時掛在好幾條串列上。 |
| 15–30 | container_of 推導 | 先手算 `offsetof`，再展開巨集。讓學生用 `kprintf("%p %p", &thing, &thing.list)` 自己驗證位址差。 |
| 30–50 | 寫 `list.h` 並做小練習 | 建 3 個 `struct item { int v; struct list_head list; }`，用 `list_for_each` 加 `list_entry` 印出每個 v。 |

### 第 3 節(50 分)：頁框與 kmalloc

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–15 | 頁框配置器 | 重點是「空閒頁自己存放 `list_head`」這個巧思：不需要額外的簿記陣列。 |
| 15–30 | kmalloc | 標頭 + first-fit。現場提問：「標頭 24 bytes，回傳的位址是幾 byte 對齊？」引出 `aligned(16)` 的修正。 |
| 30–40 | 驗收 | 全班跑 `make run`，看到 `aligned16: yes` 和 `stress test survived`。 |
| 40–50 | 製造缺陷 | 示範「只配置不釋放」的實驗：每次 `kmalloc(32)` 都吃掉整整一頁，引出作業 3-3。 |

## 作業與驗收

| 作業 | 內容 | 評分 rubric(滿分 10) |
|---|---|---|
| 3-1(必做) | 完成配置器 | `make test` 6 項 PASS 7 分；`list.h` 函式名和 Linux 一致 3 分 |
| 3-2(必做) | `heap_dump()` | 能印出每塊的位址和大小 5 分；能解釋配置、釋放前後串列的變化 5 分 |
| 3-3(挑戰) | 切割 | 先把重複的 first-fit 迴圈抽成函式 2 分；兩處都有切割，「只配置不釋放」次數約為原本的 64 倍 6 分；用 `heap_dump` 佐證 2 分 |
| 3-4(挑戰) | 合併 | 加分題：全部釋放後能合併回整頁大小的區塊 |

## 常見卡關與助教提示

| 症狀 | 原因 |
|---|---|
| `call to undeclared function 'uart_pl011_init'` | `kmain.c` 開頭少了模組 2 的那幾行 include(舊版教材的範例漏寫了) |
| 改了切割，次數卻幾乎沒變 | 只改了第一個 first-fit 迴圈。`heap_grow` 之後的第二個迴圈還是整頁拿走 |
| `mem: 0 pages free` | `__end` 的宣告寫成 `extern char *__end`(要寫成陣列 `__end[]`)，或迴圈方向寫反了 |
| `aligned16: NO` | `struct block` 沒有補到 16 的倍數 |
| `kmalloc(5000)` 回傳 NULL | 教學版一次只向頁框要一頁，這是設計上的限制 |

## 參考實作對照

```bash
git checkout m03 -- myos && cd myos
make test    # 6 項 PASS
```

實測輸出：`mem: 241535 pages free (943 MB)`、`page a=0x3afff000 b=0x3affe000 (diff=4096)`。

本週修正的教材問題：

1. `kmain.c` 範例少了 include，照抄會編譯失敗。
2. `struct block` 只有 24 bytes，「16-byte 對齊」的說法不成立，已加上 `aligned(16)`。
3. 作業 3-3 原本要求「同樣的壓力測試能跑更多次不 OOM」，但那個壓力測試每次都立刻 free，有沒有切割都不會 OOM。已改用「只配置不釋放」的實驗，並附上實測數字。
