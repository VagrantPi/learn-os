# 從 0 打造作業系統 — 教學課程

> 📖 線上閱讀版:**<https://vagrantpi.github.io/learn-os/>**

這是一套針對「剛學完基礎 C 語言的大一新生」設計的作業系統實作課程。
目標是**由底向上理解 OS 的運作與設計**,進而**看得懂 Linux kernel**,並具備**參與開源貢獻**的基本能力。硬體目標為 **Raspberry Pi 3B/4B (AArch64)**,先不做 GUI,但全程預留通用接口。

## 如何使用這套教材

1. **先讀 [`ROADMAP.md`](./ROADMAP.md)** — 了解整體規劃、選型理由與三條貫穿主線。
2. **再讀 [`CONVENTIONS.md`](./CONVENTIONS.md)** — 專案骨架、程式風格、工具鏈指令、通用接口總表。**每個模組都會用到這裡的約定**。
3. **依序完成 `modules/` 下的模組** — 每個模組是一份可獨立閱讀的完整教學檔,包含概念、程式碼、實作步驟、作業與驗收標準。

## 模組索引

| # | 檔案 | 主題 | 產出里程碑 |
|---|---|---|---|
| 0 | [`modules/00-prelude.md`](./modules/00-prelude.md) | 前導:C 到 OS 的斷層 | 在 QEMU 跑起現成裸機範例 |
| 1 | [`modules/01-boot-and-blink.md`](./modules/01-boot-and-blink.md) | 開機到點燈 | 開機進入 C,印出第一個字元 |
| 2 | [`modules/02-uart-kprintf.md`](./modules/02-uart-kprintf.md) | UART 與 kprintf | 核心能印字、能讀鍵盤回顯 |
| 3 | [`modules/03-memory.md`](./modules/03-memory.md) | 記憶體管理 + list_head | kmalloc/kfree 通過壓力測試 |
| 4 | [`modules/04-exceptions-irq-timer.md`](./modules/04-exceptions-irq-timer.md) | 例外/中斷/計時器 | 計時器中斷讓系統有「心跳」 |
| 5 | [`modules/05-scheduling.md`](./modules/05-scheduling.md) | 多工與排程 | 多 task 搶佔式並行 |
| 6 | [`modules/06-synchronization.md`](./modules/06-synchronization.md) | 同步原語 + 寫 Linux LKM | 修掉 race;交出一個核心模組 |
| 7 | [`modules/07-syscall-mmu.md`](./modules/07-syscall-mmu.md) | 使用者/核心分離、syscall、MMU | EL0 程式透過 syscall 印字 |
| 8 | [`modules/08-drivers-vfs-fat.md`](./modules/08-drivers-vfs-fat.md) | 驅動框架 + VFS + FAT | 從 SD 卡讀出檔案內容 |
| 9 | [`modules/09-shell.md`](./modules/09-shell.md) | 整合:核心 Shell | 可敲指令的完整小 OS |
| 10 | [`modules/10-extensions.md`](./modules/10-extensions.md) | 延伸:framebuffer / SMP / 網路 | 擇一實作 |
| — | [`modules/11-contributor.md`](./modules/11-contributor.md) | Contributor 工作流 + Rust 淺嚐 | 交出一個 patch/PR |

> 目前進度:**全部完成** — 基礎文件 + 模組 0~11 皆已撰寫。

## 教學設計原則(摘要)

- **每模組都有看得見的產出** — 維持新生動機的鐵律。
- **通用接口對映 Linux 真實結構** — 建立日後讀 kernel 的肌肉記憶。
- **中段就去摸真 Linux** — 模組 4、6 會實際編譯開機真 Linux、寫核心模組。
- **除錯即教學** — 全程 QEMU + GDB 單步 + UART log,把看不見的核心變可觀察。
