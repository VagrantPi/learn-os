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
| 3 記憶體 | | | | | ⬜ |
| 4 例外/中斷/計時器 | | | | | ⬜ |
| 5 排程 | | | | | ⬜ |
| 6 同步 + LKM | | | | | ⬜ |
| 7 syscall/MMU | | | | | ⬜ |
| 8 驅動/VFS/FAT | | | | | ⬜ |
| 9 Shell | | | | | ⬜ |
| 10 延伸 | | | | | ⬜ |
| 11 Contributor | | | | | ⬜ |

## 驗證環境

macOS(Apple Silicon)、Apple clang 16、Homebrew LLD 23、QEMU 11.2(`-M raspi3b`)。

## 紀錄

- 模組 0:原文程式碼可直接跑通。修正的是周邊指令:macOS 沒有 `readelf`、本機 `cc` 產生 Mach-O、缺 `ld.lld`、QEMU 會開視窗、`Ctrl-A X` 在 `-serial stdio` 下無效、GDB 改提供 LLDB 用法。
- 模組 1:原文程式碼可直接跑通。發現 QEMU 的 RAM 開機即為 0,作業 1-2「註解掉清零觀察垃圾值」在 QEMU 上看不到效果,已改為用 `-device loader` 先塞垃圾(實測有清零→0,無清零→非 0)。
- 模組 2:原文**編譯失敗**兩處(`int64_t` 未定義、`NULL` 未定義),已修。`tools/qemu-test.sh` 支援 `INPUT` 從序列埠送字,用來驗證回顯。
