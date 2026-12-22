#!/usr/bin/env bash
# 用法: tools/qemu-screendump.sh <kernel.elf> <輸出.ppm> [等幾秒,預設 4]
# 以 -display none 跑 QEMU raspi3b,等核心畫完後透過 QEMU monitor 的 screendump 擷取畫面。
# 環境變數 QEMU_EXTRA:額外 QEMU 參數(例如 -icount ...)
set -eu
elf=$1; out=$2; wait=${3:-4}
sock=$(mktemp -u /tmp/qemu-mon.XXXXXX)
qemu-system-aarch64 -M raspi3b -display none -serial null ${QEMU_EXTRA:-} \
        -monitor unix:"$sock",server,nowait -kernel "$elf" &
pid=$!
sleep "$wait"
printf 'screendump %s\n' "$out" | nc -U -w 2 "$sock" > /dev/null
sleep 1
printf 'quit\n' | nc -U -w 1 "$sock" > /dev/null || true
wait $pid 2>/dev/null || true
rm -f "$sock"
[ -s "$out" ] && echo "screendump: $out"
