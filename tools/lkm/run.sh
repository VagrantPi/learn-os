#!/bin/bash
# 沒有 Linux 機器(例如 macOS)時驗證里程碑 Y 的 LKM:
#   1. 在 arm64 Ubuntu 容器裡裝核心 + headers,編譯 SRC_DIR 裡的模組
#   2. 用同一顆核心在 QEMU virt 開機,initramfs 的 /init 會自動 insmod/cat/rmmod/dmesg
# 用法:tools/lkm/run.sh <放 hello.c、myproc.c、Makefile 的目錄>
# 需求:docker(或 OrbStack)、qemu-system-aarch64
set -e
SRC=$(cd "${1:?用法: $0 <模組原始碼目錄>}" && pwd)
HERE=$(cd "$(dirname "$0")" && pwd)
WORK=$(mktemp -d)
cp -R "$SRC" "$WORK/src"
cp "$HERE/build-in-docker.sh" "$WORK/build.sh"
docker run --rm --platform linux/arm64 -v "$WORK:/work" ubuntu:24.04 bash /work/build.sh
timeout 120 qemu-system-aarch64 -M virt -cpu cortex-a72 -m 1G -nographic \
	-kernel "$WORK/vmlinuz" -initrd "$WORK/initrd.gz" \
	-append "console=ttyAMA0 rdinit=/init quiet"
echo "(產物在 $WORK)"
