#!/bin/bash
# 模組 11:在本機演練一次 Linux 的 patch 流程(不會寄出任何東西)。
#   稀疏 clone Linux → 開分支 → 改一行註解 → commit -s → format-patch → checkpatch → get_maintainer
# 用法:tools/patch-demo.sh [工作目錄,預設 /tmp/linux-patch-demo]
set -e
DIR=${1:-/tmp/linux-patch-demo}
if [ ! -d "$DIR/.git" ]; then
        # --filter=blob:none + --sparse:只下載需要的檔案(約 30MB,而不是好幾 GB)
        git clone -q --depth 1 --filter=blob:none --sparse https://github.com/torvalds/linux.git "$DIR"
        git -C "$DIR" sparse-checkout set --no-cone /scripts/ /Documentation/process/ /Documentation/dev-tools/ \
                /drivers/tty/serial/ /MAINTAINERS /.mailmap /COPYING /CREDITS /Kbuild /Makefile /README
fi
cd "$DIR"
# checkpatch/get_maintainer 會檢查「這是不是核心原始碼根目錄」,稀疏 checkout 缺的目錄補空的即可
for d in arch include fs init ipc kernel lib; do mkdir -p $d; done

git checkout -q -B demo-patch
F=drivers/tty/serial/amba-pl011.c
# 示範用的小改動:把一行註解結尾的兩個空白改成一個(找不到就退而在檔尾加一行註解)
if grep -q 'enabled  \*/' $F; then
        sed -i.bak 's|(kept) enabled  \*/|(kept) enabled */|' $F && rm -f $F.bak
else
        echo '/* demo */' >> $F
fi
git -c user.name='Student Demo' -c user.email='student@example.com' commit -q -s -a -F - <<'MSG'
serial: amba-pl011: remove extra space in comment

Drop a double space before the closing comment marker.
No functional change.
MSG
rm -rf patches && git format-patch -1 -o patches
echo '=== checkpatch.pl --strict ==='
./scripts/checkpatch.pl --strict patches/0001-*.patch || true
echo '=== get_maintainer.pl ==='
./scripts/get_maintainer.pl --nogit patches/0001-*.patch
echo '(這只是演練:沒有執行 git send-email,什麼都沒寄出)'
