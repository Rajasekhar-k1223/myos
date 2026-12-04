#!/usr/bin/env bash
set -u

build_dir="${BUILD_DIR:-/tmp/elsea-kernel-validation-ffdacfe}"
log_dir="$build_dir/test-logs"
timeout_limit="${QEMU_TIMEOUT:-60s}"
cpu_counts="${QEMU_CPU_COUNTS:-1 2 4}"
mkdir -p "$log_dir"
cd "$build_dir"

for cpu_count in $cpu_counts; do
    serial_log="$log_dir/qemu-serial-${cpu_count}cpu.log"
    stderr_log="$log_dir/qemu-${cpu_count}cpu.stderr.log"
    set +e
    timeout --kill-after=3s "$timeout_limit" qemu-system-i386 \
        -machine pc -m 512M -smp "$cpu_count" \
        -cdrom elsea.iso -boot d \
        -display none -serial "file:$serial_log" \
        -monitor none -no-reboot -no-shutdown \
        >"$stderr_log" 2>&1
    qemu_status=$?
    printf '%s\n' "$qemu_status" > "$log_dir/qemu-${cpu_count}cpu.exit-code"
    set -e
    echo "QEMU ${cpu_count}-CPU exit code: $qemu_status (expected timeout 124)"
    if [ "$qemu_status" -ne 124 ]; then
        cat "$stderr_log"
        cat "$serial_log" 2>/dev/null || true
        exit 1
    fi

    for checkpoint in \
        'Frame allocation/free and contiguous-run self-test passed' \
        '[PAGING] Paging enabled.' \
        'Kernel heap initialized' \
        'Kernel task and per-core idle tasks initialized' \
        'Preemptive scheduler active' \
        'Kernel GUI enabled' \
        '[BOOT] Userspace init process created.' \
        '[INIT] Starting ElseaOS userspace'; do
        if ! grep -Fq "$checkpoint" "$serial_log"; then
            echo "Missing checkpoint for ${cpu_count} CPU(s): $checkpoint" >&2
            cat "$serial_log" 2>/dev/null || true
            exit 1
        fi
    done

    if [ "$cpu_count" -gt 1 ] && ! grep -Fq '[SMP] All application processors online.' "$serial_log"; then
        echo "SMP online checkpoint missing for ${cpu_count} CPU(s)" >&2
        cat "$serial_log" 2>/dev/null || true
        exit 1
    fi
    echo "QEMU ${cpu_count}-CPU boot passed; serial log: $serial_log"
done
