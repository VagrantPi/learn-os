# 進度追蹤

每一章的完成定義:
1. **參考實作**:`examples/`(模組 0)或 `myos/`(模組 1 起,累積式)可以編譯,並在 QEMU `-M raspi3b` 通過該章驗收(`make test`)。
2. **教材修正**:`modules/` 裡跑不通的程式碼或指令已修正。
3. **逐週教案**:`lesson-plans/NN-*.md` 已寫好。
4. commit + push。模組 1 起在 `myos/` 加 git tag `mNN`。

| 模組 | 參考實作 | 驗證 | 教材修正 | 教案 | 狀態 |
|---|---|---|---|---|---|
| 0 前導 | `examples/00-prelude` | `make test` PASS | macOS 工具鏈(readelf/lld/QEMU 視窗/LLDB)、作業 0-2 rubric | ✅ | ✅ 完成 |
| 1 開機點燈 | `myos/` tag `m01` | `make test` PASS;`.bss` 清零以 `-device loader` 塞垃圾對照驗證 | Makefile(llvm-objcopy fallback、`-display none`、`test`)、LLDB 對照、QEMU RAM 全 0 使 `.bss` 實驗失效的說明、工具名 | ✅ | ✅ 完成 |
| 2 UART/kprintf | `myos/` tag `m02` | `make test` 5 項 PASS(含自動輸入驗證回顯) | `types.h` 缺有號型別、`console.c` 缺 include、INT64_MIN 溢位、真機 UART 時脈 | ✅ | ✅ 完成 |
| 3 記憶體 | `myos/` tag `m03` | `make test` 6 項 PASS(含 16-byte 對齊);作業 3-3 參考解實測 241535 → 15455892 次 | `kmain.c` 缺 include、`kmalloc` 未真正 16-byte 對齊、作業 3-3 驗收無法觀察 | ✅ | ✅ 完成 |
| 4 例外/中斷/計時器 | `myos/` tag `m04` | `make test` 5 項 PASS(icount 精準計時);`brk`/`udf` 例外、作業 4-3 UART 中斷、里程碑 X 真 Linux 開機皆實測 | **新增降到 EL1**、CNTP→CNTV、缺 include、macOS 計時延遲與 icount、ESR/ELR 印出、里程碑 X 指令與實測 log、作業 4-3 位址 | ✅ | ✅ 完成 |
| 5 排程 | `myos/` tag `m05` | `make test` 5 項 PASS;協作式、不同函式 task 的搶佔、作業 5-3 競態(1000000)皆實測 | **ELR/SPSR 未保存導致 task 被劫持**、schedule 中斷狀態、ret_from_fork 開中斷、協作式 idle、作業 5-3 無法重現、缺 include | ✅ | ✅ 完成 |
| 6 同步 + LKM | `myos/` tag `m06` | `make test` 4 項 PASS(生產者-消費者、`counter = 2000000`);里程碑 Y 在 Ubuntu 24.04 核心 6.8(QEMU virt)實測 `hello.ko`、`/proc/myos` | `local_irq_save` 重複定義、semaphore lost-wakeup、缺 `sched_enqueue`、第 7 節改為完整測試、新增 `tools/lkm/run.sh`(無 Linux 機器也能做里程碑 Y) | ✅ | ✅ 完成 |
| 7 syscall/MMU | `myos/` tag `m07` | `make test` 6 項 PASS(EL0 syscall 印字、越權寫 UART 被擋 `EC=0x24`、核心存活、開 MMU 後仍 tick);拿掉 `0x40000000` 映射、使用者頁加 UXN 的反向實驗皆實測 | **舊版 MMU 開啟後計時器停擺**(T0SZ 與表層級不符、缺本地週邊映射)、L3 細切與使用者區、AP vs UXN、`el0_sync` 偏移、trap frame 存 SP_EL0、`sys_exit` 改 `task_exit` | ✅ | ✅ 完成 |
| 8 驅動/VFS/FAT | `myos/` tag `m08` | `make test` 9 項 PASS(`ls`、讀 `hello.txt`、跨 4 叢集的 `numbers.txt` 與原檔逐行一致、EL0 用 open/read 讀檔);映像放 `.data` 的反向實驗實測 | FAT 骨架補完(檔名比對、根目錄叢集鏈、LFN/刪除項判斷、起始叢集高位)、`le16/le32`、**映像放 `.data` 使 EL0 無法執行**、macOS 工具安裝、補 `vfs.c` 與 open/read syscall | ✅ | ✅ 完成 |
| 9 Shell | `myos/` tag `m09` | `make test` 11 項 PASS(自動打字:help/ls/cat/meminfo/uptime/ps/echo/未知指令/退格);非 icount 模式互動亦實測 | 補 `page_free_count`/`sched_dump`/`streq`、`cat` 改用 VFS、`%-8s` 不支援、拿掉 `tick!` 輸出、驗收輸出改為實測 | ✅ | ✅ 完成 |
| 10 延伸 | `myos/` tag `m10`(framebuffer 方向) | `make test`:序列埠 12 項 + QEMU `screendump` 逐像素比對 3 項 PASS;捲動(100 行 > 96 列)實測 | 補字型 `font8x8`(Public Domain)、fbcon 捲動/背景/`getc`、`make run-gui`、新增 `tools/qemu-screendump.sh` 與 `tools/fb-check.py`、作業 10-2 調整 | ✅ | ✅ 完成 |
| 11 Contributor | 無 `myos/` 變更;`examples/11-rust-hello/`、`tools/patch-demo.sh`、`tools/lkm-rust/` | patch 流程(format-patch、checkpatch 0 errors、get_maintainer、缺 Signed-off-by 被擋)實測;Rust 模組在 Ubuntu 24.04 Linux 6.8 編譯並於 QEMU x86_64 載入/卸載實測 | `amba-pl011.c` 路徑、Rust 建置條件(amd64、同一份 rustc、`//!`)、新版 `authors`、checkpatch 需在根目錄、DCO 用語 | ✅ | ✅ 完成 |

## 驗證環境

macOS(Apple Silicon)、Apple clang 16、Homebrew LLD 23、QEMU 11.2(`-M raspi3b`)。

## 紀錄

- 模組 0:原文程式碼可直接跑通。修正的是周邊指令:macOS 沒有 `readelf`、本機 `cc` 產生 Mach-O、缺 `ld.lld`、QEMU 會開視窗、`Ctrl-A X` 在 `-serial stdio` 下無效、GDB 改提供 LLDB 用法。
- 模組 1:原文程式碼可直接跑通。發現 QEMU 的 RAM 開機即為 0,作業 1-2「註解掉清零觀察垃圾值」在 QEMU 上看不到效果,已改為用 `-device loader` 先塞垃圾(實測有清零→0,無清零→非 0)。
- 模組 2:原文**編譯失敗**兩處(`int64_t` 未定義、`NULL` 未定義),已修。`tools/qemu-test.sh` 支援 `INPUT` 從序列埠送字,用來驗證回顯。
- 模組 3:原文 `kmain` 範例**編譯失敗**(缺 include)。`struct block` 24 bytes 使回傳位址僅 8-byte 對齊,已加 `aligned(16)`。原作業 3-3 的驗收用的壓力測試每次立即 free,有無切割都不會 OOM,改為「只配置不釋放」實驗並以參考解實測數字。
- GitHub Pages:<https://vagrantpi.github.io/learn-os/>(just-the-docs 主題),已用瀏覽器確認導覽、中文、程式碼區塊正常。
- 模組 4:**原文完全不會有中斷**。QEMU raspi3b 載入 ELF 時從 EL3 開始(真機為 EL2),教材缺少降到 EL1 的步驟;另外 CNTP 在此流程下不觸發(`ISTATUS` 恆 0),改用 CNTV。macOS + QEMU 11 計時器喚醒延遲約 80ms(100Hz → 約 12Hz),測試改用 `-icount shift=auto,sleep=off`。真 Linux(raspberrypi/firmware stable kernel8.img)在 QEMU raspi3b 開機成功,log 顯示 `started at EL2`、`arch_timer 62.50MHz`。
- 模組 5:原文三個相同 worker 看似正常,但 `kernel_entry` 未存 ELR/SPSR,換成不同函式後 task 會跳到別人的 PC(實測重現)。已修正(同步更新模組 4 的 `vectors.S`)。作業 5-3 原寫法實測 `counter = 2000000`(無競態),改為拉長讀寫空窗,實測 1000000。
- 模組 6:原文 `spinlock.h` 與 `irq.h` 重複定義 `local_irq_save`(編譯失敗);`sem_wait` 先開中斷再 `schedule()` 會重複 enqueue;`sched_enqueue` 未定義(連結失敗)。里程碑 Y 以 Docker(arm64 Ubuntu 24.04)編譯模組、再用同一顆核心在 QEMU `-M virt` 開機驗證,包成 `tools/lkm/run.sh`。
- 模組 7:原文 MMU 程式 T0SZ=16(從 L0 查)卻給 L1 表,且沒映射 `0x40000000`;因 0~1GB 湊巧恆等,能印字但計時器再也不 tick(實測)。改為 T0SZ=25 + L1/L2/L3,第一個 2MB 用 4KB 頁分出使用者區。實測發現 EL0 能否執行只看 UXN、與 AP 無關,已寫進教材。
- 模組 8:原文 FAT 程式只是骨架(沒有檔名比對,會永遠讀到第一個檔案)。`llvm-objcopy -I binary` 把 4MB 映像放進 `.data`,會把模組 7 的使用者區推出 L3 細切的第一個 2MB,EL0 程式 `EC=0x20`(實測),改用 `--rename-section` 放到 `.ramdisk`。macOS 需 `brew install dosfstools mtools`。
- 模組 9:原文用到的 `page_free_count`、`sched_dump`、`fat32_read_file`、`streq` 前面模組都沒有(連結失敗);`help` 的 `%-8s` 我們的 kprintf 不支援;模組 4 的 `tick!` 會切斷輸入。`make test` 透過 `INPUT` 自動打字驗證。
- 模組 10:選 framebuffer 方向。原文用到 `font8x8` 但未提供(連結失敗),改用 dhepper/font8x8(Public Domain)。fbcon 沒捲動會寫出 framebuffer 外(QEMU 不報錯,實測)。畫面驗證用 QEMU monitor `screendump` 擷取後逐像素比對。
- 模組 11:無 OS 程式碼,改為實測教材裡的指令。Rust 模組只能在 amd64 Ubuntu 核心上做(arm64 沒開 `CONFIG_RUST`),且 rustup 的官方 rustc 1.75.0 與 Ubuntu 自編的 1.75.0 不相容(E0514),須用 Ubuntu 的 `rustc` 套件。patch 演練使用假作者,未寄出任何東西。
- **全部 12 個模組(0～11)完成。**
