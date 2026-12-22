#!/bin/bash
# 驗證模組 11 的 Rust for Linux 核心模組:
#   1. 在 amd64 Ubuntu 24.04 容器裡裝核心 6.8 + headers + linux-lib-rust + Ubuntu 的 rustc,編譯模組
#   2. 用同一顆核心在 qemu-system-x86_64 開機,initramfs 的 /init 自動 insmod/rmmod/dmesg
# 用法:tools/lkm-rust/run.sh [模組目錄,預設 examples/11-rust-hello]
# 需求:docker(或 OrbStack,Apple Silicon 上會用 Rosetta 跑 amd64 容器)、qemu-system-x86_64
# 為什麼是 amd64:Ubuntu 只有 amd64 的核心開了 CONFIG_RUST 並提供 linux-lib-rust 套件(arm64 沒有)
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$(cd "${1:-$HERE/../../examples/11-rust-hello}" && pwd)
WORK=$(mktemp -d)
cp -R "$SRC" "$WORK/src"
cp "$HERE/build-in-docker.sh" "$WORK/build.sh"
docker run --rm --platform linux/amd64 -v "$WORK:/work" ubuntu:24.04 bash /work/build.sh
timeout 300 qemu-system-x86_64 -m 1G -nographic \
	-kernel "$WORK/vmlinuz" -initrd "$WORK/initrd.gz" \
	-append "console=ttyS0 rdinit=/init quiet"
echo "(產物在 $WORK)"
