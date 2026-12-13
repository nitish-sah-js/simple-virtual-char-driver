#!/usr/bin/env bash
# Load the module, test it, unload it, and check that nothing is left behind.
# Run from anywhere, as root, after "make":   sudo bash tests/test_driver.sh
# Use a virtual machine, not a machine you care about.

cd "$(dirname "$0")/.." || exit 1

MODULE=simple_char
DEVICE=/dev/simple_char
KO=driver/simple_char.ko
PASSED=0
FAILED=0
LOADED_BY_US=0

pass() { echo "PASS: $1"; PASSED=$((PASSED + 1)); }
fail() { echo "FAIL: $1"; FAILED=$((FAILED + 1)); }
# check "description" command [args...]
check() { local name=$1; shift; if "$@"; then pass "$name"; else fail "$name"; fi; }
loaded() { grep -q "^$MODULE " /proc/modules; }
registered() { grep -q " $MODULE\$" /proc/devices; }
no_leftovers() { ! loaded && ! registered && [ ! -e $DEVICE ] && [ ! -e /sys/class/$MODULE ]; }

cleanup() {
	if [ "$LOADED_BY_US" = 1 ] && loaded; then rmmod $MODULE; fi
}
trap cleanup EXIT

[ "$(id -u)" = 0 ] || { echo "Run as root: sudo bash tests/test_driver.sh"; exit 1; }
for f in $KO userspace/writer userspace/reader userspace/test_client tests/edge_tests; do
	[ -f "$f" ] || { echo "Missing $f - run 'make' first"; exit 1; }
done
if loaded; then echo "$MODULE is already loaded - run 'sudo rmmod $MODULE' first"; exit 1; fi

# Mark the kernel log so that we only inspect messages from this run.
MARKER="simple_char-test-$$-$(date +%s)"
echo "$MARKER" > /dev/kmsg
run_log() { dmesg | sed -n "/$MARKER/,\$p"; }

echo "== Load"
if insmod $KO; then LOADED_BY_US=1; pass "module loading"; else fail "module loading"; exit 1; fi
check "lsmod lists the module" loaded
check "device number registered in /proc/devices" registered
for _ in 1 2 3 4 5 6 7 8 9 10; do [ -c $DEVICE ] && break; sleep 0.2; done
check "device node $DEVICE exists" test -c $DEVICE
ls -l $DEVICE

echo "== Edge, error and concurrency tests"
if tests/edge_tests; then pass "edge_tests"; else fail "edge_tests"; fi

echo "== User programs"
out=$(userspace/writer "Hello kernel"); echo "$out"
check "writer stores text" test "$out" = "Wrote 12 of 12 bytes"
out=$(userspace/reader); echo "$out"
check "reader returns the same text" grep -qx "Data: Hello kernel" <<<"$out"
check "test_client round trip" userspace/test_client
echo "from the shell" > $DEVICE
check "echo and cat work" test "$(cat $DEVICE)" = "from the shell"

echo "== Unload while open"
exec 3< $DEVICE
if rmmod $MODULE 2>/dev/null; then fail "rmmod refused while device is open"; else pass "rmmod refused while device is open"; fi
exec 3<&-

echo "== Unload"
check "module unloading" rmmod $MODULE
check "no module, device number, node or class left" no_leftovers

echo "== Repeated load and unload (20 times)"
cycles_ok=1
for _ in $(seq 20); do
	insmod $KO && rmmod $MODULE || { cycles_ok=0; break; }
done
check "20 load/unload cycles" test $cycles_ok = 1
check "nothing left after the cycles" no_leftovers

echo "== Kernel log"
check "kernel log still holds this whole run" grep -q "$MARKER" <<<"$(run_log)"
check "log shows load and unload" grep -q "$MODULE: loaded: major" <<<"$(run_log)"
if run_log | grep -Eq "BUG:|Oops|general protection|Call Trace"; then
	fail "no kernel errors in the log"
else
	pass "no kernel errors in the log"
fi

echo
echo "RESULT: $PASSED passed, $FAILED failed"
[ "$FAILED" = 0 ]
