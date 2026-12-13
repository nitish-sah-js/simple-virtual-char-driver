#!/usr/bin/env bash
# Runs inside the container. The project is mounted read-only at /project.
# Argument "shell": boot the VM with the driver loaded and give you a prompt.
set -euo pipefail

KVER=$(ls /lib/modules | sort -V | tail -1)
KDIR=/lib/modules/$KVER/build
echo "### Kernel under test: $KVER"

rm -rf /work && cp -r /project /work
cd /work
make clean KDIR="$KDIR" >/dev/null 2>&1 || true
rm -f userspace/writer userspace/reader userspace/test_client tests/edge_tests

echo "### Build (W=1 enables extra kernel warnings)"
make -C driver KDIR="$KDIR" W=1
make user LDFLAGS=-static
modinfo driver/simple_char.ko

# A second copy with another module name. Loading it while the first is loaded
# makes class_create() fail, which exercises the error path in schar_init().
mkdir /tmp/dup
cp driver/simple_char.c /tmp/dup/simple_dup.c
echo "obj-m += simple_dup.o" > /tmp/dup/Makefile
make -C "$KDIR" M=/tmp/dup modules >/dev/null

echo "### Create the initial RAM filesystem"
ROOT=/tmp/root
mkdir -p $ROOT/{bin,sbin,proc,sys,dev,tmp,project}
cp /bin/busybox $ROOT/bin/
cp /bin/bash-static $ROOT/bin/bash
cp -r driver userspace tests $ROOT/project/
cp /tmp/dup/simple_dup.ko $ROOT/
cp /opt/vm/vm_init.sh $ROOT/init
chmod +x $ROOT/init
(cd $ROOT && find . | cpio -o -H newc --quiet | gzip) > /tmp/initramfs.gz

echo "### Boot the virtual machine"
ACCEL=tcg
[ -w /dev/kvm ] && ACCEL=kvm

if [ "${1:-}" = shell ]; then
	exec qemu-system-x86_64 \
		-accel $ACCEL -m 512 -smp 4 -nographic -no-reboot \
		-kernel "/boot/vmlinuz-$KVER" -initrd /tmp/initramfs.gz \
		-append "console=ttyS0 quiet loglevel=1 panic=-1 simple_shell"
fi

timeout 600 qemu-system-x86_64 \
	-accel $ACCEL -m 512 -smp 4 -nographic -no-reboot \
	-kernel "/boot/vmlinuz-$KVER" -initrd /tmp/initramfs.gz \
	-append "console=ttyS0 quiet loglevel=1 panic=-1 log_buf_len=4M" | tee /tmp/console.log

grep -q "^VM-EXIT-STATUS=0" /tmp/console.log
