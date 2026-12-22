# 逐週教案總覽(16 週 × 每週 3 小時)

> 這裡是 [`ROADMAP.md`](../ROADMAP.md) 第八節 TODO「把各模組展開成逐週細部教案」的成果。
> 每個模組一份教案檔,內容是**授課者用的**:每週目標、課堂時間切分、示範順序、作業與驗收。
> 學生讀的教材仍是 [`modules/`](../modules/);可跑的參考程式碼在 [`examples/00-prelude`](https://github.com/VagrantPi/learn-os/tree/main/examples/00-prelude) 與 [`myos/`](https://github.com/VagrantPi/learn-os/tree/main/myos)。

## 預設假設

- 一學期 16 週,每週一次 3 小時(切成 3 節 × 50 分鐘,中間各休 10 分鐘)。
- 學生自備筆電(macOS / Linux / Windows+WSL),環境以 QEMU `-M raspi3b` 為主,真機為選修。
- 每週有一份作業,下週上課前繳交;重實作、輕考試。
- 每個模組的參考實作在 `myos/` 以 **git tag** 標記(`m01` … `m10`),授課者可用 `git checkout m03` 取得「模組 3 做完時」的完整程式碼當解答或補救起點。

## 16 週配置

| 週 | 模組 | 主題 | 當週可展示的成果 | 教案 |
|---|---|---|---|---|
| 1 | 0 | 前導:C → OS 的斷層 | QEMU 印出 `Hello from bare metal!` | [00](./00-prelude.md) |
| 2 | 1 | 開機到點燈 | 自己寫的 `boot.S`+`linker.ld` 開機進 C | [01](./01-boot-and-blink.md) |
| 3 | 2 | UART 與 kprintf | `kprintf` 印格式化字串、鍵盤回顯 | [02](./02-uart-kprintf.md) |
| 4 | 3 | 記憶體管理 + list_head | `kmalloc/kfree` 通過壓力測試 | [03](./03-memory.md) |
| 5 | 4 | 例外與例外向量 | 故意觸發例外並印出 ESR/ELR | [04](./04-exceptions-irq-timer.md) |
| 6 | 4 | 中斷與計時器 + ★里程碑 X | 每秒一次 tick;開機一個真 Linux | 同上 |
| 7 | 5 | 上下文切換(協作式) | 兩個 task 用 `yield` 交替印字 | [05](./05-scheduling.md) |
| 8 | 5 | 搶佔式排程 | 計時器驅動的 round-robin | 同上 |
| 9 | 6 | 同步原語 + ★里程碑 Y | 修掉 race;交出一個 Linux LKM | [06](./06-synchronization.md) |
| 10 | 7 | EL0/EL1 分離與 syscall | EL0 程式透過 `svc` 印字 | [07](./07-syscall-mmu.md) |
| 11 | 7 | MMU 與頁表 | 開啟 MMU 後系統照常運作 | 同上 |
| 12 | 8 | 驅動框架 + block device | 讀出 SD 卡第 0 磁區(MBR 簽章 55AA) | [08](./08-drivers-vfs-fat.md) |
| 13 | 8 | VFS + FAT32 | 從 SD 卡讀出檔案內容 | 同上 |
| 14 | 9 | 整合:核心 Shell | `ls / cat / meminfo / ps` 可用 | [09](./09-shell.md) |
| 15 | 10 | 延伸(擇一)+ 期末專題啟動 | framebuffer / SMP / ELF 載入器擇一 | [10](./10-extensions.md) |
| 16 | 11 | Contributor 工作流 + 期末展示 | 交出一個 patch/PR;專題 demo | [11](./11-contributor.md) |

**彈性調整**

- **營隊/密集版(約 8 天)**:每天上一個「週」的前兩節;模組 7 的 MMU、模組 8 的 FAT 改為示範不實作,模組 10 刪除。
- **進度落後時的優先刪減順序**:模組 10 → 模組 7 的 MMU(保留 syscall)→ 模組 8 的寫入功能。模組 4、5 絕不壓縮(全課最難、最關鍵)。
- **真機時段**:建議第 2、6、14 週各留 20 分鐘「燒真機儀式」,讓有板子的學生上台展示。

## 每份教案的固定結構

1. 本週目標(學生做完能說/能做什麼)
2. 課前準備(授課者要先驗證的東西、要發的檔案)
3. 課堂流程(3 節 × 50 分鐘,含示範、實作、討論)
4. 作業與驗收(對應 `modules/` 的作業編號 + 評分 rubric)
5. 常見卡關與助教提示
6. 參考實作對照(`examples/` 或 `myos/` 的哪個 tag、怎麼跑自動驗證)
