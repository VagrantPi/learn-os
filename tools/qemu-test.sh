#!/usr/bin/env bash
# 用法: tools/qemu-test.sh <kernel.elf> <期望出現的字串(grep -E)>... [-- 選項]
#   環境變數:
#     TIMEOUT   QEMU 最多跑幾秒(預設 5)
#     INPUT     要從序列埠「打」進去的字串(可用 \n,會逐字慢慢送)
#     MACHINE   QEMU 機型(預設 raspi3b)
#     QEMU_EXTRA 額外 QEMU 參數(例如 -drive ...)
# 每個期望字串都要出現在 UART 輸出裡,否則回傳 1。輸出完整 log 方便除錯。
set -u
elf=$1; shift
TIMEOUT=${TIMEOUT:-5}
MACHINE=${MACHINE:-raspi3b}
log=$(mktemp)
if [ -n "${INPUT:-}" ]; then
        # 先等核心開機,再一個字一個字送(模擬人打字)
        ( sleep 1; printf '%b' "$INPUT" | while IFS= read -r -n1 ch; do
                [ -z "$ch" ] && ch=$'\n'
                printf '%s' "$ch"; sleep 0.05; done; sleep "$TIMEOUT" ) |
        timeout "$TIMEOUT" qemu-system-aarch64 -M "$MACHINE" -display none \
                -serial stdio ${QEMU_EXTRA:-} -kernel "$elf" > "$log" 2>&1
else
        timeout "$TIMEOUT" qemu-system-aarch64 -M "$MACHINE" -display none \
                -serial stdio ${QEMU_EXTRA:-} -kernel "$elf" < /dev/null > "$log" 2>&1
fi
sed -e 's/\r$//' "$log" | grep -v 'terminating on signal'
fail=0
for pat in "$@"; do
        if grep -qE -- "$pat" "$log"; then
                echo "[PASS] $pat"
        else
                echo "[FAIL] 找不到: $pat"; fail=1
        fi
done
rm -f "$log"
exit $fail
