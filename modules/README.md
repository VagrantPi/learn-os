# 課程模組

學生用的教材。請依序閱讀，每個模組都可以單獨讀，內容包含概念說明、完整程式碼、實作步驟、作業和驗收標準。

| # | 檔案 | 主題 | 產出里程碑 |
|---|---|---|---|
| 0 | [`modules/00-prelude.md`](./00-prelude.md) | 前導:C 到 OS 的斷層 | 在 QEMU 跑起現成裸機範例 |
| 1 | [`modules/01-boot-and-blink.md`](./01-boot-and-blink.md) | 開機到點燈 | 開機進入 C,印出第一個字元 |
| 2 | [`modules/02-uart-kprintf.md`](./02-uart-kprintf.md) | UART 與 kprintf | 核心能印字、能讀鍵盤回顯 |
| 3 | [`modules/03-memory.md`](./03-memory.md) | 記憶體管理 + list_head | kmalloc/kfree 通過壓力測試 |
| 4 | [`modules/04-exceptions-irq-timer.md`](./04-exceptions-irq-timer.md) | 例外/中斷/計時器 | 計時器中斷讓系統有「心跳」 |
| 5 | [`modules/05-scheduling.md`](./05-scheduling.md) | 多工與排程 | 多 task 搶佔式並行 |
| 6 | [`modules/06-synchronization.md`](./06-synchronization.md) | 同步原語 + 寫 Linux LKM | 修掉 race;交出一個核心模組 |
| 7 | [`modules/07-syscall-mmu.md`](./07-syscall-mmu.md) | 使用者/核心分離、syscall、MMU | EL0 程式透過 syscall 印字 |
| 8 | [`modules/08-drivers-vfs-fat.md`](./08-drivers-vfs-fat.md) | 驅動框架 + VFS + FAT | 從 SD 卡讀出檔案內容 |
| 9 | [`modules/09-shell.md`](./09-shell.md) | 整合:核心 Shell | 可敲指令的完整小 OS |
| 10 | [`modules/10-extensions.md`](./10-extensions.md) | 延伸:framebuffer / SMP / 網路 | 擇一實作 |
| — | [`modules/11-contributor.md`](./11-contributor.md) | Contributor 工作流 + Rust 淺嚐 | 交出一個 patch/PR |

> 開始之前，請先讀 [`ROADMAP.md`](../ROADMAP.md) 和 [`CONVENTIONS.md`](../CONVENTIONS.md)。
> 各模組的參考實作放在 GitHub repo 的 [`myos/`](https://github.com/VagrantPi/learn-os/tree/main/myos)，用 git tag 標記(`m01`、`m02`…)。
