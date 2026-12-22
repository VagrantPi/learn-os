#!/bin/bash
# 由 tools/lkm-rust/run.sh 在 amd64 Ubuntu 24.04 容器裡執行
set -e
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
V=6.8.0-155-generic
apt-get install -y -qq --no-install-recommends linux-headers-$V linux-lib-rust-$V linux-image-unsigned-$V linux-modules-$V \
  build-essential busybox-static cpio kmod rustc >/dev/null
# 核心是用 Ubuntu 自己編的 rustc 1.75.0 建置的;模組必須用「同一份」編譯器(rustup 的官方 1.75.0 也不行)
rustc --version
cd /work/src
make -C /lib/modules/$V/build M=$PWD modules 2>&1 | tail -30
ls -la *.ko
cp /boot/vmlinuz-$V /work/vmlinuz
R=/work/rootfs; rm -rf $R; mkdir -p $R/bin $R/proc $R/sys
cp /bin/busybox $R/bin/; for a in sh insmod rmmod lsmod dmesg mount poweroff grep; do ln -sf busybox $R/bin/$a; done
cp /work/src/*.ko $R/
cat > $R/init <<'INIT'
#!/bin/sh
mount -t proc proc /proc; mount -t sysfs sys /sys
echo "=== RUST LKM TEST START ==="
insmod /myos_rust_hello.ko && lsmod | grep myos
rmmod myos_rust_hello
dmesg | grep myos-rust
echo "=== RUST LKM TEST END ==="
poweroff -f
INIT
chmod +x $R/init
(cd $R && find . | cpio -o -H newc 2>/dev/null | gzip) > /work/initrd.gz
