# 教案 — 第 15 週|模組 10：延伸：framebuffer(SMP、網路擇一)

> 學生教材：[`modules/10-extensions.md`](../modules/10-extensions.md)
> 參考實作：[`myos/`](https://github.com/VagrantPi/learn-os/tree/main/myos) 的 tag `m10`(`git checkout m10 -- myos && cd myos && make test`)。參考實作做的是 framebuffer 方向。

本週是「兌現」的一週：模組 2 設計的 `struct char_device`，現在只要多一個實作，就能把 `kprintf` 的輸出搬到螢幕上。建議全班先一起做 framebuffer，進度快的組再挑 SMP 或網路。

## 本模組目標

上完這週，學生能：

1. 說明 mailbox 是 CPU 和 GPU 之間的訊息通道，並數出回應裡 framebuffer 位址和 pitch 的位置。
2. 用點陣字型把字元畫成像素，處理換行、退格、捲動。
3. 把 framebuffer 包成 `char_device`，用一行 `console_set` 切換輸出裝置，並說出這個設計從模組 2 一路走來的脈絡。
4. (選)說出 SMP 與網路方向各自會用到前面哪些模組。

## 課前準備(授課者)

- [ ] `git checkout m10 -- myos` 後跑 `make test`，確認序列埠 12 項與畫面比對 3 項都 PASS。
- [ ] 確認 `make run-gui` 會開出 QEMU 視窗(教室電腦若是遠端桌面，改投影 `make test` 產生的 `screen.ppm`)。
- [ ] 準備投影：模組 2 的 `char_device` 程式碼和本週的 `fbcon` 並排。
- [ ] 想挑 SMP 的組：先讀 `arch/arm64/kernel/smp_spin_table.c`，並準備模組 1 讓其他核心停下來的那段 `boot.S`。

## 第 1 節(50 分)：mailbox 與像素

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–10 | 回顧 | 模組 2 的承諾：「未來 framebuffer 也實作同一介面，`kprintf` 完全不用改。」今天來兌現。 |
| 10–30 | mailbox | 畫 CPU → mailbox → GPU。逐格數 `mbox[]`：tag、大小、請求/回應碼、值。讓學生自己算出位址在 `mbox[19]`、pitch 在 `mbox[24]`。 |
| 30–50 | 像素 | `fb_pixel` 為什麼用 pitch 而不是 `width * 4`(每列尾端可能有對齊用的空間)。先畫一條彩色線條當作「看到東西」的第一步。 |

## 第 2 節(50 分)：字型與 fbcon

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–15 | 點陣字型 | 在黑板上用 `'A'` 的 8 個 byte 畫出字形；最低位元是最左邊。 |
| 15–40 | 實作 `fbcon` | `fb_char` 要連背景一起畫、`fbcon_putc` 處理 `\n`、`\b`、捲動；`getc` 回傳 -1。 |
| 40–50 | 兌現 | `console_set(screen)` → 一百行 kprintf → `console_set(uart)`。`make run-gui` 看螢幕，終端機看 shell。 |

## 第 3 節(50 分)：反思 + 其他方向

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–15 | 為什麼要捲動 | 1024×768 只有 96 列字。不捲動的話，第 97 列起寫到 framebuffer 後面不屬於你的記憶體；QEMU 不會報錯，真機才會出事。引導學生思考「沒當機 ≠ 正確」。 |
| 15–35 | 作業 10-4 抽象回顧 | 分組列出這學期遇到的所有「函式指標表」：`char_device`、`irq_chip`、`syscall_table`、`block_device`、`file_ops`、shell 的 `commands`。 |
| 35–50 | SMP / 網路導覽 | SMP 會讓模組 6 的 spinlock 第一次真正被多核心同時搶；網路裝置一樣是「實作某個介面的驅動」(`struct net_device`)。 |

## 作業與驗收

| 作業 | 內容 | 評分 rubric(滿分 10) |
|---|---|---|
| 10-1(必做) | 完成一個方向 | framebuffer：螢幕顯示正確文字 6 分；`console_set` 雙向切換 2 分；捲動正確 2 分 |
| 10-2(framebuffer) | tee + 彩色 | shell 同時出現在序列埠與螢幕 6 分；錯誤訊息變色 4 分 |
| 10-3(SMP) | 多核排程 | 加分題：`ps` 顯示 task 在不同核心，壓力測試不崩 |
| 10-4(必做) | 抽象回顧 | 列出至少 5 個函式指標表並對應到 Linux 6 分；心得 4 分 |

## 常見卡關與助教提示

| 症狀 | 原因 |
|---|---|
| 連結錯誤 `font8x8` 未定義 | 舊版教材沒附字型；用 `drivers/font8x8.c` |
| 畫面全黑 | mailbox 失敗(檢查 `mbox[1] == 0x80000000`)，或 `-display none` 下用肉眼看不到(改 `make run-gui`) |
| 字左右顛倒 | 位元順序弄反；這份字型最低位元是最左邊 |
| 字形歪斜、每列錯開 | 用 `width * 4` 代替 pitch |
| 捲動或退格後殘留舊字 | `fb_char` 只畫亮的像素，沒畫背景 |
| `console_set(screen)` 後 shell 一打字就當機 | `getc` 設成 NULL |

## 參考實作對照

```bash
git checkout m10 -- myos && cd myos
make test       # 序列埠 12 項 + 畫面逐像素比對 3 項
make run-gui    # 開 QEMU 視窗看 framebuffer
```

本模組修正的教材問題：

1. 舊版用到 `font8x8` 卻沒有提供，連結會失敗。已加入 Public Domain 的 dhepper/font8x8(`drivers/font8x8.c`)。
2. 舊版 fbcon 沒有捲動(超過 96 列就寫到 framebuffer 外)、只畫前景像素、`getc` 是 NULL。已修正。
3. 舊版說「預設 raspi3b 會有顯示輸出」，但本課的 Makefile 一直用 `-display none`，所以新增 `make run-gui`。
4. 新增 `tools/qemu-screendump.sh` 與 `tools/fb-check.py`，用 QEMU monitor 擷取畫面並逐像素比對文字，讓 framebuffer 也能自動驗收。
5. 作業 10-2 原本要求的捲動已放進教材，改為「tee console + 彩色」。
