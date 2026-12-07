#!/usr/bin/env bash
#
# ZilOS headless boot smoke test.
#
# Everything the kernel prints is mirrored to COM1, so we boot the ISO in QEMU
# with the serial port wired to a file and assert on the log. Three scenarios:
#
#   1. live    : ISO only, no disk  -> must reach the shell in live session mode
#   2. install : autoinstall ISO + blank IDE disk -> must install and boot
#   3. rust    : the in-kernel Rust core must run its self test at boot
#
# Exits non-zero and dumps the log tail on failure.

set -u

WORK="$(cd "$(dirname "$0")/.." && pwd)"
cd "$WORK"

QEMU="${QEMU:-qemu-system-i386}"
MEM="${MEM:-64}"
BOOT_TIMEOUT="${BOOT_TIMEOUT:-45}"
LOG_DIR="$WORK/build/test-logs"
mkdir -p "$LOG_DIR"

fail=0
NIC=(-netdev user,id=n0 -device rtl8139,netdev=n0)

run_case() {
    local name="$1"; shift
    local expect="$1"; shift
    local log="$LOG_DIR/$name.log"

    echo "--- case: $name ---"
    rm -f "$log"

    timeout "$BOOT_TIMEOUT" "$QEMU" \
        -m "$MEM" \
        -display none \
        -serial "file:$log" \
        -no-reboot \
        "$@" >/dev/null 2>&1

    local rc=$?
    # 124 = timeout, expected: the kernel just sits at the shell prompt
    if [ $rc -ne 124 ] && [ $rc -ne 0 ]; then
        echo "  note: qemu exited with $rc"
    fi

    if [ ! -s "$log" ]; then
        echo "  FAIL: no serial output at all"
        fail=1
        return
    fi

    while IFS= read -r line; do
        [ -z "$line" ] && continue
        if grep -qF "$line" "$log"; then
            echo "  ok  : $line"
        else
            echo "  FAIL: missing from serial log -> $line"
            fail=1
        fi
    done <<< "$expect"
}

# scenario 1: live session (CD only, no disk)
run_case live "$(cat <<'EOF'
ZilOS successfully booted.
No ATA disk attached - starting a LIVE session.
Rust core: 4/4 checks passed
EOF
)" -cdrom zilos.iso -boot d "${NIC[@]}"

# scenario 2: unattended install onto a blank IDE disk
rm -f build/test-disk.img
dd if=/dev/zero of=build/test-disk.img bs=1M count=64 status=none

run_case install "$(cat <<'EOF'
Unattended install starting...
Unattended install done.
ZilOS successfully booted.
Rust core: 4/4 checks passed
EOF
)" -cdrom zilos-autoinstall.iso -boot d "${NIC[@]}" \
    -drive file=build/test-disk.img,format=raw,index=0,media=disk,if=ide

echo
if [ $fail -eq 0 ]; then
    echo "SMOKE TEST PASSED (logs in $LOG_DIR)"
else
    echo "SMOKE TEST FAILED"
    for l in "$LOG_DIR"/*.log; do
        echo "======= $l (tail) ======="
        tail -n 30 "$l"
    done
fi

exit $fail
