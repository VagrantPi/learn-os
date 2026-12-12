# 從 0 打造作業系統 — 教材 Roadmap

> 目標學生:剛學完基礎 C 語言的大一新生
> 最終目標:**由底向上理解作業系統的運作與設計**,進而**看得懂 Linux kernel**,並具備**參與開源工具貢獻 (contributor)** 的基本能力
> 硬體目標:可運行於 Raspberry Pi(先不做 GUI,但預留通用接口)

---

## 一、定案與選型

| 決策 | 定案 | 理由 |
|---|---|---|
| 目標硬體 | Raspberry Pi 3B/3B+ 或 4B,一律 **AArch64 (ARMv8-A, 64-bit)** | QEMU 有良好模擬 (`raspi3b`),真機便宜好取得;**RPi 5 (BCM2712) 不建議當教學目標**(RP1 南橋、開機流程不同,裸機資料少) |
| 主要開發環境 | 先 **QEMU 模擬**開發,里程碑再燒真機 | 迭代快、可接 GDB 單步;避免新生反覆插拔 SD 卡 |
| 語言 | **C 為主** + 最小量 ARM 組語(僅開機、上下文切換、例外向量三處);**尾段淺嚐 Rust** | 符合「剛學完 C」的起點;Rust 只在收尾單元花約 1 週體驗 Rust for Linux |
| 建置 | `aarch64-none-elf-gcc` 交叉工具鏈 + Makefile + 手寫 linker script,後期進化成 Kconfig 風格 | 讓學生看見「編譯→連結→映像檔」全貌,並為讀懂 Linux 建置系統鋪路 |
| 通用接口做法 | 全程 **C struct + 函式指標**(HAL / device model / VFS) | 「先不做 GUI 但預留接口」的核心手段;並刻意對映 Linux 真實結構 |
| 貢獻目標 | 以 **Linux kernel 為預設終點**,保留彈性(收尾同時示範 mailing-list patch 與 GitHub PR 兩種流程) | 使用者尚未確定最終工具,先鋪最泛用的路 |

**預設時數**:一學期 16 週、每週 3 小時 + 每週作業。自學/營隊可壓縮,模組順序不變。

---

## 二、三條貫穿全課的主線

1. **每個模組都要有「看得見的產出」**(LED 閃爍、UART 印字、能排程、能敲 shell),而不是先鋪三週理論 —— 這是維持新生動機的鐵律。
2. **通用接口對映 Linux 真實結構** —— 你寫的每個介面都對應 Linux 的真實物件,建立肌肉記憶,日後翻 kernel 是「認得出來」而非「從零看起」。
3. **中段就去摸真 Linux** —— 不等自製 OS 全做完才碰 kernel;半途插入「編譯開機真 Linux + 寫核心模組」,讓兩條線互相印證。

### 通用接口 ↔ Linux 對照表

| 你在 toy OS 寫的 | 對應的 Linux 真實物件 | 讓你日後看得懂… |
|---|---|---|
| `struct char_device { putc; getc }` | `struct file_operations` | 所有字元裝置驅動 |
| `struct block_device` | `struct block_device_operations` | 儲存子系統 |
| `struct vfs / file_ops` | VFS 的 `dentry / inode / file` | 檔案系統層 |
| `irq_chip` + `request_irq()` | Linux `request_irq()` | 中斷子系統 |
| 自製 `switch_context` | `__switch_to` / `schedule()` | 排程器 |
| syscall 分派表 | `sys_call_table` | 系統呼叫路徑 |

**兩個必教的 Linux 慣用法**(不學會這兩個,讀 kernel 一定卡):
- **侵入式鏈結串列 `list_head` + `container_of`** —— 於模組 3 引入,模組 5 用來串 task queue。
- **Kconfig / Makefile 建置模型** —— 後期把 build 進化成「有設定選項、可開關功能」的小型 Kconfig 風格。

---

## 三、最終路線圖(定版)

```
前導 Week0   C→OS 斷層、ARM 組語最小集、交叉工具鏈
模組 1  開機點燈(bare metal hello)
模組 2  UART + kprintf              → 接口對映 file_operations
模組 3  記憶體管理 + 引入 list_head / container_of
模組 4  例外 / 中斷 / 計時器(request_irq 對齊 Linux)
        ★ 里程碑 X:編譯並開機真 Linux,看它的開機 / 中斷 log
模組 5  多工與排程(用 list_head 串佇列)
模組 6  同步原語(製造 race 再修好)
        ★ 里程碑 Y(必修):寫一個 Linux LKM(/proc 或字元驅動)
模組 7  使用者 / 核心分離、syscall、MMU
        ★ 對照練習:追 Linux write() 路徑 vs 你自己的
模組 8  驅動框架 + VFS + FAT(對映 Linux VFS)
模組 9  整合 shell
模組 10 延伸:framebuffer(證明 GUI 接口早備好)/ SMP / 網路 擇一
收尾    Contributor 工作流 + Rust for Linux 淺嚐 + 交出一個 patch/PR
```

---

## 四、模組細節

### 前導 Week0 — C 到 OS 的斷層(約 1 週)
補齊新生三塊缺口,不寫 OS,只建立心智模型:
1. **記憶體與指標的真相**:stack/heap/全域/程式碼段、位址就是數字、`volatile` 的意義(為 MMIO 鋪路)。
2. **一段 C 如何變成能跑的東西**:預處理→編譯→組譯→連結→載入;介紹 `objdump`、`readelf`,親眼看反組譯。
3. **計算機組織極簡版**:暫存器、指令、記憶體匯流排、「CPU 開機後從固定位址抓指令」;ARM 組語只教 6~8 條(`mov/ldr/str/b/bl/cmp/ret`)。
- **產出**:在 QEMU 跑一支現成裸機範例並看到輸出,建立信心。

### 模組 1 — 開機到點燈(Bare Metal Hello)
- **核心概念**:交叉編譯、freestanding(無 stdlib)、linker script、`_start`、記憶體佈局、MMIO、GPIO。
- **組語**:最小開機碼(設 stack pointer、清 BSS、跳進 `kmain`)。
- **通用接口**:第一次引入 HAL——`gpio_set()` 是介面,BCM2837 暫存器操作是實作。
- **里程碑**:LED 閃爍(或 QEMU 印一字元)。整門課的信心錨點。

### 模組 2 — UART 與 `kprintf`
- **核心概念**:序列埠、輪詢式 I/O、為什麼 OS 開發最先做「印字」。
- **通用接口**:`struct char_device { int (*putc)(char); int (*getc)(void); }`;UART 是第一個實作,未來 framebuffer console 也實作同介面——**這就是為 GUI 預留的接口**。
- 自製精簡 `printf`(不依賴 libc);練習寫「假的第二實作」(如 QEMU semihosting)體會抽象價值。
- **里程碑**:`kprintf("kernel alive\n")` 並能讀鍵盤回顯。

### 模組 3 — 記憶體管理基礎
- **核心概念**:實體記憶體佈局、stack 從哪來、BSS/heap、對齊。
- 配置器由淺到深:**bump allocator → free-list → 簡單 page allocator**(buddy 概念可選)。
- **★ 引入 `list_head` / `container_of`**(Linux 慣用法)。
- **通用接口**:`kmalloc / kfree`。
- **里程碑**:能動態配置/釋放,記憶體壓力測試不崩。

### 模組 4 — 例外、中斷與計時器
- **核心概念**:AArch64 exception level、例外向量表、同步例外 vs IRQ、ARM Generic Timer、中斷控制器。
- **組語**:向量表與現場保存(save/restore registers)。
- **通用接口**:`struct irq_chip { enable; ack }` + `request_irq(num, handler)`(命名對齊 Linux)。
- **★ 里程碑 X**:在同一顆樹莓派上編譯並開機一個真 Linux kernel,打開 UART console 看開機訊息——「它做的事跟我一樣,只是大很多」。
- **里程碑**:計時器每秒觸發中斷,印 tick 計數——系統開始有心跳。

### 模組 5 — 多工與排程
- **核心概念**:task/thread、context(暫存器現場)、上下文切換、協作式 vs 搶佔式。
- **組語**:`switch_context`(唯一較硬的一段,值得花時間)。
- **通用接口**:`struct task`(用 `list_head` 串佇列)、可替換的 `struct scheduler { pick_next }`(先 round-robin,作業改優先權)。
- **里程碑**:多個 task 並行印訊息;再用計時器中斷做成搶佔式。

### 模組 6 — 同步原語
- **核心概念**:競態、關中斷、spinlock、semaphore/mutex;先用模組 5 的並行 task 製造 bug 再修好。
- **★ 里程碑 Y(必修)**:寫一個 Linux 核心模組 (LKM),例如一個 `/proc` 項目或最簡字元裝置驅動——**看懂 kernel 與成為 contributor 之間最重要的踏腳石**。
- **里程碑**:修掉故意設計的共享計數器 race condition。

### 模組 7 — 使用者/核心分離與系統呼叫
- **核心概念**:EL1/EL0、`svc` 指令、系統呼叫慣例、MMU 與虛擬記憶體(頁表、位址轉換)。全課最抽象,放後面。
- **通用接口**:syscall 分派表 `syscall_table[]`。
- **★ 對照練習**:用 Bootlin Elixir + 本地 `ctags/cscope`,把 Linux 的 `write()` 路徑和你自己的並排看——骨架一模一樣。
- **里程碑**:一支跑在 EL0 的使用者程式,透過 `write` syscall 印字(不能直接碰硬體)。

### 模組 8 — 裝置驅動框架與檔案系統
- **核心概念**:driver model、block device、SD/EMMC 讀寫、FAT32、VFS 抽象。
- **通用接口(抽象高潮)**:
  - `struct block_device { read_block; write_block }`
  - `struct file_ops { open/read/write/close }` + `struct vfs`
  - FAT 是 VFS 的第一個實作;之後任何 fs 都插得進來(對映 Linux VFS)。
- **里程碑**:從 SD 卡讀出一個檔案並印出內容。

### 模組 9 — 整合:核心 Shell
- 串起 UART 輸入、VFS、task、記憶體,做極簡 shell(`ls / cat / meminfo / ps / run`),能載入執行 SD 卡上的使用者程式。
- **里程碑**:期末可展示的「一個真的作業系統」。

### 模組 10 — 延伸(依時間擇一)
framebuffer 驅動(**此時只是實作既有的 display 介面,證明 GUI 接口早就備好**)、mailbox property、多核心啟動 (SMP)、簡單網路、ELF 載入器。

### 收尾 — Contributor 工作流 + Rust 淺嚐
- **讀原始碼技能**:Bootlin Elixir、`ctags/cscope`、`git log`/`git blame` 追程式碼來歷、讀 `Documentation/` 的習慣。
- **Git 進階**:branch、rebase、寫好 commit message、拆 patch。
- **社群流程(示範兩種)**:Linux 的 mailing list + `git send-email` + `checkpatch.pl`;一般專案的 GitHub/GitLab PR。
- **找第一個可貢獻點**:文件修正、`Documentation/`、staging 驅動、good-first-issue——先求走完一次流程,再求難度。
- **Rust for Linux 淺嚐(約 1 週)**:用 Rust 重寫一個你已用 C 寫過的最小字元裝置模組,只體會「同一個 kernel 介面換成 Rust 長怎樣」,不深入 ownership/lifetime。
- **畢業成就**:實際交出一個 patch/PR。

---

## 五、通用接口清單(即使不做 GUI 也先定義好)

| 介面 | 首個實作 | 未來(含 GUI)如何接入 |
|---|---|---|
| `char_device` | UART | framebuffer text console 實作同介面,`kprintf` 不用改 |
| `display` / `framebuffer`(先定義空介面) | 無(留白) | 模組 10 補上 HDMI framebuffer,GUI 疊在其上 |
| `block_device` | SD/EMMC | USB 隨身碟、ramdisk |
| `irq_chip` | BCM2837 IC | GIC (RPi4)、其他平台 |
| `vfs` / `file_ops` | FAT32 | ext2、自製 fs |
| `scheduler` | Round-robin | 優先權、CFS 概念 |

---

## 六、評量與教學法

- **每模組一個可執行作業**(改排程策略、加 syscall、修 race),重實作輕考試。
- **除錯即教學**:全程 GDB attach QEMU 單步 + UART log,把「看不見的核心」變可觀察——對新生士氣最關鍵。
- **從 QEMU 到真機的「畢業儀式」**:每個大里程碑鼓勵(非強制)燒到真樹莓派,親眼看反應,維持動機。
- **期末專題**:2~3 人一組,在既有介面上加一個新裝置驅動或新檔案系統,驗收「抽象接口是否真的好擴充」。

---

## 七、參考教材

- **s-matyukevich / raspberry-pi-os** — AArch64、C、樹莓派、循序漸進,最貼近本大綱,建議當主教材骨架。
- **rust-raspberrypi-OS-tutorials** — 結構極佳(Rust),抽象接口設計值得借鏡。
- **OSDev.org Wiki** — 工具鏈、linker script、例外處理百科。
- **Valvers "Bare Metal Programming on RPi"**、**dwelch67 raspberrypi** — 最小可跑範例庫。
- **《Operating Systems: Three Easy Pieces》(OSTEP)** — 免費、白話,理論輔讀,對新生比恐龍書友善。
- **Bootlin Elixir** — Linux 原始碼線上交叉索引,讀 kernel 必備。
- ARMv8-A Programmer's Guide / BCM2837 peripherals 手冊 — 查暫存器用。

---

## 八、待展開項目 (TODO)

- [ ] 將各模組展開成逐週細部教案(逐週目標、講解順序、程式碼骨架、作業題、驗收標準)
- [ ] 確認樹莓派型號(3B / 4B → 影響中斷控制器與是否 GIC)
- [ ] 確認實際時數(一學期 / 密集營隊 → 影響模組 7、8 是否納入必修)
- [ ] 確認最終想貢獻的工具(→ 收斂收尾單元方向)
