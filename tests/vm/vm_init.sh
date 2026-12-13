#!/bin/bash
# The first process inside the throwaway VM.
/bin/busybox --install -s /bin
export PATH=/bin:/sbin
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mount -t devtmpfs devtmpfs /dev
# Keep kernel messages out of the console; dmesg still records them.
echo 1 > /proc/sys/kernel/printk

echo "### Inside VM: $(uname -r)"

if grep -qw simple_shell /proc/cmdline; then
	export PATH=$PATH:/project/userspace
	cd /project
	insmod driver/simple_char.ko
	echo
	echo "simple_char is loaded: $(ls -l /dev/simple_char)"
	echo "Try:  writer \"hello\"   reader   test_client   cat /dev/simple_char"
	echo "Type exit to shut the machine down."
	# A new session with a controlling terminal, so Ctrl+C works.
	(exec setsid cttyhack bash)
	poweroff -f
fi
bash /project/tests/test_driver.sh
status=$?

echo "== Failed initialisation must undo its own steps"
if insmod /project/driver/simple_char.ko; then
	if insmod /simple_dup.ko 2>/dev/null; then
		echo "FAIL: duplicate module loaded"; status=1
	elif [ "$(grep -cE ' simple_(char|dup)$' /proc/devices)" = 1 ]; then
		echo "PASS: failed init released its device number"
	else
		echo "FAIL: device number leaked"; status=1
	fi
	dmesg | grep "simple_dup:"
	rmmod simple_char || status=1
else
	echo "FAIL: could not load for the failure test"; status=1
fi

echo "== Log sample from the first load"
dmesg | grep "simple_char:" | head -12

echo "VM-EXIT-STATUS=$status"
poweroff -f
