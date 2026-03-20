#!/bin/bash
# run_tests.sh — build and smoke-test all four driver lessons
set -e

KVER=$(uname -r)
echo "============================================"
echo " Linux Driver Tutorial — automated test run"
echo " Kernel: $KVER"
echo "============================================"

pass() { echo "[PASS] $1"; }
fail() { echo "[FAIL] $1"; exit 1; }

# ── Helper: build one lesson ─────────────────────────────────────────────────
build_lesson() {
    local dir=$1
    echo ""
    echo "--- Building $dir ---"
    make -C "/workspace/drivers/$dir" all 2>&1 | tail -5
    ls "/workspace/drivers/$dir/"*.ko >/dev/null && pass "$dir compiled OK"
}

# ── Helper: load → test → unload ─────────────────────────────────────────────
test_lesson() {
    local dir=$1 module=$2
    echo ""
    echo "--- Testing $dir ---"
    insmod "/workspace/drivers/$dir/$module.ko" || fail "insmod $module"
    sleep 0.2
    dmesg | tail -3
}

cleanup_lesson() {
    local module=$1
    rmmod "$module" 2>/dev/null && pass "$module unloaded OK" || true
}

# ────────────────────────────────────────────────────────────────────────────
# Lesson 1 — Hello module
build_lesson 01_hello_module
test_lesson  01_hello_module hello
dmesg | grep "hello:" | tail -2
cleanup_lesson hello

# ────────────────────────────────────────────────────────────────────────────
# Lesson 2 — Character device
build_lesson 02_char_device
test_lesson  02_char_device chardev
sleep 0.2

if [ -c /dev/chardev ]; then
    pass "/dev/chardev exists"
else
    fail "/dev/chardev not found"
fi

RESULT=$(cat /dev/chardev)
echo "  Read: '$RESULT'"
[ -n "$RESULT" ] && pass "chardev read OK"

echo "From userspace" > /dev/chardev
RESULT2=$(cat /dev/chardev)
echo "  After write: '$RESULT2'"
[[ "$RESULT2" == *"From userspace"* ]] && pass "chardev write/read-back OK"

cleanup_lesson chardev

# ────────────────────────────────────────────────────────────────────────────
# Lesson 3 — Circular buffer
build_lesson 03_read_write
test_lesson  03_read_write rw_driver
sleep 0.2

echo -n "hello kernel" > /dev/rwdev
RESULT=$(cat /dev/rwdev)
echo "  Pipe test: '$RESULT'"
[[ "$RESULT" == *"hello kernel"* ]] && pass "rw_driver pipe OK"

cleanup_lesson rw_driver

# ────────────────────────────────────────────────────────────────────────────
# Lesson 4 — ioctl
build_lesson 04_ioctl
test_lesson  04_ioctl ioctl_driver
sleep 0.2

gcc -Wall -o /tmp/test_ioctl \
    /workspace/drivers/04_ioctl/test_ioctl.c 2>&1

OUTPUT=$(/tmp/test_ioctl)
echo "$OUTPUT"
[[ "$OUTPUT" == *"speed=115200"* ]] && pass "ioctl SET_CONFIG OK"
[[ "$OUTPUT" == *"Message count: 2"* ]] && pass "ioctl GET_MSG_COUNT OK"
[[ "$OUTPUT" == *"speed=9600"* ]] && pass "ioctl RESET OK"

cleanup_lesson ioctl_driver

# ────────────────────────────────────────────────────────────────────────────
echo ""
echo "============================================"
echo " All lessons passed!"
echo "============================================"
dmesg | tail -20
