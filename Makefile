CC      = gcc -m32
AS      = gcc -m32
CFLAGS  = -m32 -std=gnu99 -ffreestanding -O0 -g -Wall -Wextra -Isrc -Ilvgl -fno-pie -fno-pic -fno-stack-protector -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0
LDFLAGS = -m32 -T src/linker.ld -nostdlib -no-pie -Wl,--build-id=none

SRCS_C = src/kernel.c src/gdt.c src/idt.c src/keyboard.c \
         src/string.c src/sprintf.c src/pmm.c src/paging.c \
         src/kheap.c src/pit.c src/rtc.c src/shell.c src/tar.c \
         src/task.c src/tss.c src/syscall.c src/user.c \
         src/vesa.c src/bmp.c src/mouse.c src/wm.c src/nk_backend.c \
         src/snake.c src/calc.c src/installer.c src/clock.c src/wallpaper.c \
         src/paint.c src/ata.c src/fs.c src/fat16.c src/explorer.c src/speaker.c \
         src/minesweeper.c src/settings.c src/elf.c src/pci.c src/rtl8139.c \
         src/ethernet.c src/arp.c src/ipv4.c src/ipv6.c src/icmp.c src/sb16.c src/uhci.c \
         src/usb.c src/usb_hid.c src/pipe.c \
         src/sysmon.c src/calendar.c src/screenshot.c \
         src/diskutil.c src/weather.c src/fontview.c src/charmap.c src/recorder.c \
         src/search.c src/ttf.c src/vector.c src/music.c src/udp.c src/tcp.c src/browser.c src/html5.c \
         src/acpi.c src/apic.c src/smp.c src/ahci.c src/nvme.c src/ext2.c src/dns.c src/widget.c \
         src/imgview.c src/login.c src/wifi.c src/ssl.c \
         src/dhcp.c \
         src/fat32.c \
         src/signal.c \
         src/png.c \
         src/jpeg.c \
         src/mathf.c \
         src/svg.c \
         src/nostdio.c \
         src/nvg_backend.c \
         src/gl_backend.c \
         src/lv_desktop.c \
         src/lv_font_inter_700_48.c \
         src/lv_font_inter_400_16.c \
         src/lv_font_inter_500_16.c \
         src/lv_font_inter_600_16.c \
         src/freetype.c \
         src/spirv.c \
         src/vk_backend.c \
         src/mixer.c \
         src/xhci.c \
         src/spreadsheet.c \
         src/video_player.c \
         src/pdf.c \
         src/usb_msc.c \
         src/raw_socket.c \
         src/vfs.c \
         src/ipc.c \
         src/textedit.c \
         src/swap.c \
         src/ac97.c \
         src/wav.c \
         src/sdl_shim.c \
         src/ai.c \
         src/crypto.c \
         src/firewall.c \
         src/i18n.c \
         src/pkg.c \
         src/ota.c \
         src/appstore.c \
         src/bluetooth.c \
         src/voice.c \
         src/fde.c \
         src/tpm.c \
         src/gpu.c \
         src/bsplash.c \
         src/gif_splash.c \
         src/lv_port_disp.c \
         src/lv_port_indev.c

SRCS_S = src/boot.S src/gdt_flush.S src/isr.S src/context_switch.S

LVGL_DIR = lvgl
LVGL_SRCS = $(shell find $(LVGL_DIR)/src -name \*.c)
LVGL_OBJS = $(LVGL_SRCS:.c=.o)

OBJS = $(SRCS_C:.c=.o) $(SRCS_S:.S=.o) $(LVGL_OBJS)

lvgl_patch:
	@if [ ! -f lvgl/.patched ] && [ -f patches/lvgl_dropdown_fix.patch ]; then \
		echo "Applying LVGL patches..."; \
		cd lvgl && git apply ../patches/lvgl_dropdown_fix.patch; \
		touch .patched; \
	fi

all: lvgl_patch elsea.iso

src/trampoline.h: src/trampoline.asm
	nasm -f bin src/trampoline.asm -o src/trampoline.bin
	xxd -i src/trampoline.bin > src/trampoline.h

src/smp.o: src/smp.c src/trampoline.h
	$(CC) $(CFLAGS) -c $< -o $@

src/%.o: src/%.c
	$(CC) $(CFLAGS) -c $< -o $@

src/%.o: src/%.S
	$(AS) -c $< -o $@

elsea.bin: $(OBJS) src/linker.ld
	$(CC) $(LDFLAGS) $(OBJS) -o $@ -lgcc

disk.img:
	dd if=/dev/zero of=disk.img bs=512 count=65536
	mkfs.fat -F 16 -n "ELSEAOS" disk.img

ext2_disk.img:
	dd if=/dev/zero of=ext2_disk.img bs=512 count=65536
	mkfs.ext2 -F ext2_disk.img

nvme_disk.img:
	dd if=/dev/zero of=nvme_disk.img bs=512 count=16384

# Dual BIOS + UEFI bootable ISO.
# grub-mkrescue includes i386-pc (BIOS) + x86_64-efi (UEFI) when both
# grub-efi-amd64-bin and grub-pc-bin packages are installed.

hello.elf: hello.c
	$(CC) -m32 -ffreestanding -fno-pie -fno-pic -nostdlib -no-pie -Wl,--build-id=none -Wl,-Ttext=0x08048000 hello.c -o hello.elf
	cp hello.elf initrd/hello.elf

# Build the minimal userspace C library as a static object. The kernel ELF
# loader intentionally rejects PT_DYNAMIC until bounded relocation support is
# implemented, so bundled programs must not depend on a runtime libc.so.
src/libc/libc_user.o: src/libc/libc.c
	$(CC) -m32 -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-pie -c $< -o $@

initrd/c4.elf: src/compiler/c4.c src/libc/libc_user.o src/libc/crt0.o
	$(CC) -m32 -nostdlib -fno-builtin -fno-stack-protector -fno-pie -no-pie -T src/linker_user.ld src/libc/crt0.o src/compiler/c4.c src/libc/libc_user.o -o $@

initrd/test_pipe.elf: src/test_pipe.c src/libc/libc_user.o src/libc/crt0.o
	$(CC) -m32 -nostdlib -fno-builtin -fno-stack-protector -fno-pie -no-pie -T src/linker_user.ld src/libc/crt0.o src/test_pipe.c src/libc/libc_user.o -o $@

initrd/bin/ls.elf: src/coreutils/ls.c src/libc/libc_user.o src/libc/crt0.o
	mkdir -p initrd/bin
	$(CC) -m32 -nostdlib -fno-builtin -fno-stack-protector -fno-pie -no-pie -T src/linker_user.ld src/libc/crt0.o src/coreutils/ls.c src/libc/libc_user.o -o $@

initrd/bin/cat.elf: src/coreutils/cat.c src/libc/libc_user.o src/libc/crt0.o
	mkdir -p initrd/bin
	$(CC) -m32 -nostdlib -fno-builtin -fno-stack-protector -fno-pie -no-pie -T src/linker_user.ld src/libc/crt0.o src/coreutils/cat.c src/libc/libc_user.o -o $@

initrd/bin/echo.elf: src/coreutils/echo.c src/libc/libc_user.o src/libc/crt0.o
	mkdir -p initrd/bin
	$(CC) -m32 -nostdlib -fno-builtin -fno-stack-protector -fno-pie -no-pie -T src/linker_user.ld src/libc/crt0.o src/coreutils/echo.c src/libc/libc_user.o -o $@

initrd/bin/init.elf: src/coreutils/init.c src/libc/libc_user.o src/libc/crt0.o
	mkdir -p initrd/bin
	$(CC) -m32 -nostdlib -fno-builtin -fno-stack-protector -fno-pie -no-pie -T src/linker_user.ld src/libc/crt0.o src/coreutils/init.c src/libc/libc_user.o -o $@

initrd/bin/compositor.elf: src/coreutils/compositor.c src/libc/libc_user.o src/libc/crt0.o
	mkdir -p initrd/bin
	$(CC) -m32 -nostdlib -fno-builtin -fno-stack-protector -fno-pie -no-pie -T src/linker_user.ld src/libc/crt0.o src/coreutils/compositor.c src/libc/libc_user.o -o $@

initrd/bin/terminal.elf: src/coreutils/terminal.c src/libc/libc_user.o src/libc/crt0.o
	mkdir -p initrd/bin
	$(CC) -m32 -nostdlib -fno-builtin -fno-stack-protector -fno-pie -no-pie -T src/linker_user.ld src/libc/crt0.o src/coreutils/terminal.c src/libc/libc_user.o -o $@

initrd/bin/audio.elf: src/coreutils/audio.c src/libc/libc_user.o src/libc/crt0.o
	mkdir -p initrd/bin
	$(CC) -m32 -nostdlib -fno-builtin -fno-stack-protector -fno-pie -no-pie -T src/linker_user.ld src/libc/crt0.o $< src/libc/libc_user.o -o $@

elsea.iso: elsea.bin disk.img hello.elf initrd/c4.elf initrd/test_pipe.elf initrd/bin/ls.elf initrd/bin/cat.elf initrd/bin/echo.elf initrd/bin/init.elf initrd/bin/compositor.elf initrd/bin/terminal.elf initrd/bin/audio.elf
	mkdir -p isodir/boot/grub
	cp elsea.bin isodir/boot/elsea.bin
	cp grub/grub.cfg isodir/boot/grub/grub.cfg
	cd initrd && tar -cvf ../isodir/boot/initrd.tar \
	    --exclude='bsplash_*.bin' \
	    --exclude='gif_splash.bin' \
	    --exclude='libc.so' \
	    .
	grub-mkrescue -o elsea.iso isodir \
	    --modules="normal part_gpt part_msdos fat iso9660 multiboot2 search" 2>&1
	truncate -s 2G elsea.iso

run: elsea.iso disk.img ext2_disk.img nvme_disk.img
	qemu-system-i386 -m 2048M -cdrom elsea.iso \
	    -drive file=disk.img,format=raw,index=0,media=disk \
	    -drive file=ext2_disk.img,format=raw,if=none,id=ahcidisk -device ahci,id=ahci -device ide-hd,drive=ahcidisk,bus=ahci.0 \
	    -drive file=nvme_disk.img,format=raw,if=none,id=nvmedisk -device nvme,serial=deadbeef,drive=nvmedisk \
	    -netdev user,id=n0 -device rtl8139,netdev=n0 \
	    -audiodev pa,id=snd0 -device sb16,audiodev=snd0 \
	    -usb -device usb-tablet \
	    -serial stdio \
	    -monitor unix:/tmp/qemu-monitor.sock,server,nowait \
	    -boot d -smp 4 \
	    -vga std


run-uefi: elsea.iso disk.img
	qemu-system-i386 -cdrom elsea.iso \
	    -drive file=disk.img,format=raw,index=0,media=disk \
	    -netdev user,id=n0 -device rtl8139,netdev=n0 \
	    -audiodev pa,id=snd0 -device sb16,audiodev=snd0 \
	    -bios /usr/share/ovmf/OVMF.fd -boot d -smp 4 2>/dev/null || \
	qemu-system-i386 -cdrom elsea.iso \
	    -drive file=disk.img,format=raw,index=0,media=disk \
	    -netdev user,id=n0 -device rtl8139,netdev=n0 \
	    -audiodev pa,id=snd0 -device sb16,audiodev=snd0 \
	    -boot d -smp 4

debug: elsea.iso disk.img
	qemu-system-i386 -cdrom elsea.iso \
	    -drive file=disk.img,format=raw,index=0,media=disk \
	    -boot d -s -S -no-reboot -no-shutdown \
	    -serial stdio 2>&1 | tee qemu_debug.log &
	gdb elsea.bin -ex "target remote :1234"


# Generate boot splash BMP frames and initrd/bsplash_WxH.bin.
# Resolution is auto-detected from grub/grub.cfg.
# Override with: make splash INPUT_VIDEO=myvideo.mp4 FPS=12 RES=1920x1080
INPUT_VIDEO ?= in_this_video_remove_apple_ima.mp4
FPS         ?= 15
RES         ?= auto

splash:
	python3 make_bmp_splash.py $(INPUT_VIDEO) $(FPS) $(RES)

clean:
	rm -f src/*.o src/libc/*.o elsea.bin elsea.iso hello.elf
	rm -f initrd/hello.elf initrd/libc.so initrd/c4.elf initrd/test_pipe.elf
	rm -f initrd/bin/*.elf
	rm -rf isodir
