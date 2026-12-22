# 教案 — 第 9 週|模組 6：同步原語 + 第一個 Linux 核心模組

> 學生教材：[`modules/06-synchronization.md`](../modules/06-synchronization.md)
> 參考實作：[`myos/`](https://github.com/VagrantPi/learn-os/tree/main/myos) 的 tag `m06`(`git checkout m06 -- myos && cd myos && make test`)
> LKM 驗證工具：[`tools/lkm/run.sh`](https://github.com/VagrantPi/learn-os/tree/main/tools/lkm)(沒有 Linux 機器時用)

本模組只排一週，節奏較緊：第 1、2 節修好模組 5 的競態並做出 semaphore，第 3 節跳進真 Linux 寫核心模組(里程碑 Y)。

## 本模組目標

上完這週，學生能：

1. 用「讀、改、寫三步被打斷」解釋競態，指出臨界區在哪。
2. 實作三種鎖：關中斷、spinlock(`ldaxr/stlxr`)、會睡眠的 semaphore，並說出各自適用的情境。
3. 解釋 semaphore 的 lost-wakeup：為什麼要在**關著中斷**的狀態下呼叫 `schedule()`。
4. 在真 Linux 核心編譯、載入、卸載自己的模組，並建立一個 `/proc` 項目。
5. 把 `struct proc_ops` 對應回模組 2 自己設計的 `char_device`。

## 課前準備(授課者)

- [ ] `git checkout m06 -- myos` 後跑 `make test`，確認 4 項都 PASS(生產者-消費者 3 輪、`counter = 2000000`)。
- [ ] 準備模組 5 的「無鎖版」對照：同一份 `inc_task` 拿掉 `spin_lock` 和 `local_irq_save`，預期 `counter` 約 1000000。
- [ ] 準備里程碑 Y 的環境，三選一：
  1. 教室有樹莓派：先裝好 `raspberrypi-kernel-headers`。
  2. 學生有 Linux：確認 `ls /lib/modules/$(uname -r)/build` 存在。
  3. 只有 Mac：先跑一次 `tools/lkm/run.sh <模組目錄>`，讓 Docker 映像和套件先下載好(第一次約需數分鐘)。
- [ ] 準備 lost-wakeup 的板書時序圖(第 2 節用，見下)。

## 第 1 節(50 分)：競態與前兩種鎖

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–10 | 回顧 | 跑無鎖版，`counter` 約 1000000。請學生回想模組 5 為什麼剛好少一半。 |
| 10–20 | 臨界區 | 把 `counter++` 拆成 `ldr/add/str` 三行組語，在中間畫出計時器中斷插進來的位置。 |
| 20–30 | 方法一：關中斷 | `local_irq_save/restore` 已在 `irq.h`，直接套上。強調兩個限制：多核無效，臨界區要極短。 |
| 30–45 | 方法二：spinlock | 講 `ldaxr/stlxr` 的「我讀的時候沒人動過，才准我寫」語意。現場寫 `spin_lock`。 |
| 45–50 | 提問 | 「單核上只用 spinlock 不關中斷，會發生什麼事？」(答：持鎖的 task 被搶佔，另一個 task 原地空轉到下一次 tick。) |

## 第 2 節(50 分)：會睡眠的 semaphore

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–10 | 為什麼要睡 | spinlock 空轉浪費整個時間片。等待時間長(等 I/O、等資料)就該讓出 CPU。 |
| 10–25 | 實作 | `TASK_BLOCKED`、`wait_list`、`sem_wait` 把自己掛上去後 `schedule()`、`sem_post` 喚醒並 `sched_enqueue`。 |
| 25–40 | lost-wakeup(本節重點) | 畫時序圖：A 在 `sem_wait` 裡設好 `TASK_BLOCKED` 並掛上 wait list，**先開中斷**，再呼叫 `schedule()`。如果開中斷後立刻被搶佔，B 執行 `sem_post` 把 A 放回 run queue；接著 A 自己再走進 `schedule()`。結果 A 被排進 run queue 兩次，串列壞掉。修法：關著中斷呼叫 `schedule()`，由 `schedule()` 內部的 `local_irq_save/restore` 處理。 |
| 40–50 | 驗收 | `make test`：消費者等到生產者 post 才印出 `got item N`，`counter = 2000000`。 |

## 第 3 節(50 分)：★ 里程碑 Y：第一個 Linux 核心模組

| 時間 | 活動 | 說明 |
|---|---|---|
| 0–10 | 從自己的 OS 跳到 Linux | `pr_info` 對 `kprintf`，`module_init` 對「在 kmain 呼叫初始化函式」。 |
| 10–30 | hello.ko | 寫 hello.c 和 kbuild Makefile，跑 `make`、`insmod`、`dmesg`、`lsmod`、`rmmod`。Mac 的同學用 `tools/lkm/run.sh`，輸出裡會看到 `myos-hello: loaded!`。 |
| 30–45 | /proc/myos | 寫 myproc.c，`cat /proc/myos`。對照 `struct proc_ops` 和模組 2 的 `struct char_device`：都是「一組函式指標 + 註冊」。 |
| 45–50 | 對映與預告 | Elixir 搜 `spin_lock`、`down`/`up`。預告模組 7：使用者程式要怎麼安全地「呼叫」核心？ |

## 作業與驗收

| 作業 | 內容 | 評分 rubric(滿分 10) |
|---|---|---|
| 6-1(必做) | 三種鎖 | `counter == 2000000` 4 分；三種鎖都有實作 3 分；能說出各自適用情境 3 分 |
| 6-2(必做) | `TASK_BLOCKED` + 生產者-消費者 | 消費者正確等待與被喚醒 5 分；能解釋 lost-wakeup 與為什麼關著中斷呼叫 `schedule()` 5 分 |
| 6-3(必做，里程碑 Y) | hello.ko | `dmesg` 有載入/卸載訊息 6 分；`lsmod` 截圖 2 分；說明 `module_init` 對應自己 OS 的哪個步驟 2 分 |
| 6-4(挑戰) | `/proc/myos` 印經過秒數 | 加分題：每次 `cat` 秒數會增加；寫出 `proc_ops` 與 `char_device` 的對應 |

## 常見卡關與助教提示

| 症狀 | 原因 |
|---|---|
| 編譯錯誤：`local_irq_save` 重複定義 | 在 `spinlock.h` 又定義了一次。應改為 `#include "irq.h"` |
| 連結錯誤：`sched_enqueue` 未定義 | 模組 5 的 `sched.c` 沒有這個函式，要照教材補上 |
| 生產者-消費者跑一陣子後當機或某 task 消失 | `sem_wait` 先開中斷才呼叫 `schedule()`，造成重複 enqueue(lost-wakeup) |
| 加了鎖結果還是少 | 兩個 task 用了不同的鎖，或鎖沒包住讀、改、寫三步 |
| `insmod` 報 `Invalid module format` / version magic | headers 版本和執行中的核心不同 |
| 編譯 LKM 出現 `the compiler differs from the one used to build the kernel` | gcc 小版本不同，主版本一樣就可以忽略 |
| Mac 上 `tools/lkm/run.sh` 報 `Cannot connect to the Docker daemon` | Docker/OrbStack 沒有啟動 |

## 參考實作對照

```bash
git checkout m06 -- myos && cd myos
make test                                   # 4 項 PASS
../tools/lkm/run.sh <放 hello.c、myproc.c、Makefile 的目錄>   # 里程碑 Y
```

本模組修正的教材問題：

1. `spinlock.h` 重複定義 `local_irq_save/restore`，和 `irq.h` 同時 include 時編譯失敗。已改為 include `irq.h`。
2. `sem_wait` 在呼叫 `schedule()` 前先恢復中斷，會造成 lost-wakeup / 重複 enqueue。已移除。
3. 教材用了 `sched_enqueue` 但模組 5 沒有定義，已補上程式片段。
4. 第 7 節原本只有片段，已改成可以直接執行的完整 `kmain.c`(生產者-消費者 + 兩個上鎖的計數 task)。
5. 里程碑 Y 原本只能在 Linux 機器上做。已新增 `tools/lkm/run.sh`，實測 Ubuntu 24.04 核心 6.8 上 `hello.ko`、`/proc/myos` 都能正常運作。
