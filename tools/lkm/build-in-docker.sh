#!/bin/bash
set -e
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
V=$(apt-cache depends linux-image-generic | awk '/linux-image-[0-9]/{print $2; exit}' | sed 's/linux-image-//')
echo "kernel version: $V"
apt-get install -y -qq --no-install-recommends linux-image-unsigned-$V linux-modules-$V linux-headers-$V build-essential busybox-static cpio kmod >/dev/null
cp /boot/vmlinuz-$V /work/vmlinuz
cd /work/src && make -C /lib/modules/$V/build M=$PWD modules
# initramfs:busybox + 兩個模組 + 自動測試腳本
R=/work/rootfs; rm -rf $R; mkdir -p $R/{bin,proc,sys,dev}
cp /bin/busybox $R/bin/; for a in sh insmod rmmod lsmod dmesg cat mount poweroff sleep grep echo; do ln -sf busybox $R/bin/$a; done
cp /work/src/*.ko $R/
cat > $R/init <<'INIT'
#!/bin/sh
mount -t proc proc /proc; mount -t sysfs sys /sys
echo "=== LKM TEST START ==="
insmod /hello.ko && lsmod | grep hello
insmod /myproc.ko && cat /proc/myos
rmmod hello; rmmod myproc
dmesg | grep -E "myos-hello"
echo "=== LKM TEST END ==="
poweroff -f
INIT
chmod +x $R/init
(cd $R && find . | cpio -o -H newc 2>/dev/null | gzip) > /work/initrd.gz
ls -la /work/vmlinuz /work/initrd.gz /work/src/*.ko
