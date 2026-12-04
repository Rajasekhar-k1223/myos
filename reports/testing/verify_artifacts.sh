#!/usr/bin/env bash
set -euo pipefail

build_dir="${BUILD_DIR:-/tmp/elsea-kernel-validation-ffdacfe}"
cd "$build_dir"

for binary in \
    hello.elf \
    initrd/c4.elf initrd/test_pipe.elf \
    initrd/bin/ls.elf initrd/bin/cat.elf initrd/bin/echo.elf \
    initrd/bin/init.elf initrd/bin/compositor.elf \
    initrd/bin/terminal.elf initrd/bin/audio.elf; do
    test -s "$binary"
    header="$(readelf -h "$binary")"
    grep -Eq 'Class:.*ELF32' <<< "$header"
    grep -Eq 'Type:.*EXEC' <<< "$header"
    if readelf -l "$binary" | grep -Eq '^[[:space:]]*(INTERP|DYNAMIC)[[:space:]]'; then
        echo "Unexpected dynamic-link metadata: $binary" >&2
        exit 1
    fi
    echo "Verified static ELF32: $binary"
done

test -s elsea.bin
test -s elsea.iso
file elsea.bin elsea.iso
grub-file --is-x86-multiboot2 elsea.bin
echo "Verified Multiboot2 kernel"
stat -c 'ISO: %n; %s bytes; %b allocated 512-byte blocks' elsea.iso
xorriso -indev elsea.iso -ls /boot/

tar -tf isodir/boot/initrd.tar | grep -E '(^|/)(hello\.elf|logo\.bmp|elsea_bg\.bmp|font\.ttf|init\.elf)$'
printf 'Warnings in build log: '
grep -c 'warning:' /tmp/elsea-kernel-build.log || true
