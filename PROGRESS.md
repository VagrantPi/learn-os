# 進度追蹤

每一章的完成定義:
1. **參考實作**:`examples/`(模組 0)或 `myos/`(模組 1 起,累積式)可以編譯,並在 QEMU `-M raspi3b` 通過該章驗收(`make test`)。
2. **教材修正**:`modules/` 裡跑不通的程式碼或指令已修正。
3. **逐週教案**:`lesson-plans/NN-*.md` 已寫好。
4. commit + push。模組 1 起在 `myos/` 加 git tag `mNN`。

| 模組 | 參考實作 | 驗證 | 教材修正 | 教案 | 狀態 |
|---|---|---|---|---|---|
| 0 前導 | `examples/00-prelude` | `make test` PASS | macOS 工具鏈(readelf/lld/QEMU 視窗/LLDB)、作業 0-2 rubric | ✅ | ✅ 完成 |
| 1 開機點燈 | | | | | ⬜ |
| 2 UART/kprintf | | | | | ⬜ |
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
