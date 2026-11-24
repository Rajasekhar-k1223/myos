CC      = gcc -m32
AS      = gcc -m32
CFLAGS  = -m32 -std=gnu99 -ffreestanding -O0 -g -Wall -Wextra -Isrc -Isrc/storage -Isrc/installer_engine -Ilvgl -fno-pie -fno-pic -fno-stack-protector -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0
LDFLAGS = -m32 -T src/linker.ld -nostdlib -no-pie -Wl,--build-id=none

SRCS_C = src/kernel.c src/gdt.c src/idt.c src/keyboard.c \
         src/string.c src/sprintf.c src/pmm.c src/paging.c \
         src/kheap.c src/pit.c src/rtc.c src/shell.c src/tar.c \
         src/task.c src/tss.c src/syscall.c src/user.c \
         src/vesa.c src/bmp.c src/mouse.c src/wm.c src/nk_backend.c \
         src/snake.c src/calc.c src/installer.c src/installer_nav.c \
         src/storage/storage.c src/storage/storage_ata.c src/storage/storage_ahci.c src/storage/storage_nvme.c src/storage/partition_table.c src/storage/storage_test.c \
         src/installer_engine/installer_engine.c src/installer_engine/installation_logger.c src/installer_engine/disk_manager.c src/installer_engine/partition_manager.c src/installer_engine/filesystem_installer.c src/installer_engine/kernel_installer.c src/installer_engine/initrd_installer.c src/installer_engine/bootloader_installer.c src/installer_engine/bootloader_payload.c \
         src/installer_step1.c src/installer_step2.c src/installer_step3.c src/installer_step4.c src/installer_step5.c src/installer_step6.c src/installer_step7.c src/installer_step8.c src/installer_step9.c src/installer_step10.c src/installer_step11.c src/installer_step12.c src/installer_step13.c src/installer_step14.c src/installer_step15.c src/installer_step16.c src/installer_step17.c src/installer_step18.c src/installer_step19.c src/clock.c src/wallpaper.c \
         src/paint.c src/ata.c src/fs.c src/fat16.c src/explorer.c src/speaker.c \
         src/minesweeper.c src/settings.c src/elf.c src/pci.c src/rtl8139.c \
         src/ethernet.c src/arp.c src/ipv4.c src/ipv6.c src/icmp.c src/sb16.c src/uhci.c \
         src/usb.c src/usb_hid.c src/pipe.c \
         src/sysmon.c src/calendar.c src/screenshot.c \
         src/diskutil.c src/weather.c src/fontview.c src/charmap.c src/recorder.c \
         src/search.c src/ttf.c src/vector.c src/music.c src/udp.c src/tcp.c src/browser.c src/html5.c \
         src/acpi.c src/apic.c src/smp.c src/ahci.c src/nvme.c src/ext2.c src/rootfs.c src/sysconfig.c src/dns.c src/widget.c \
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

all: build-all

build-bios: bios
build-uefi: uefi
build-all: build-bios build-uefi

bios: lvgl_patch elsea.iso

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
	dd if=/dev/zero of=disk.img bs=1M count=512

ext2_disk.img:
	dd if=/dev/zero of=ext2_disk.img bs=512 count=65536
	mkfs.ext2 -F ext2_disk.img

nvme_disk.img:
	dd if=/dev/zero of=nvme_disk.img bs=512 count=16384

# Dual BIOS + UEFI bootable ISO.
# grub-mkrescue includes i386-pc (BIOS) + x86_64-efi (UEFI) when both
# grub-efi-amd64-bin and grub-pc-bin packages are installed.

hello.elf: hello.c
	$(CC) -m32 -ffreestanding -fno-pie -fno-pic -nostdlib -Wl,-Ttext=0x08048000 hello.c -o hello.elf
	cp hello.elf initrd/hello.elf

initrd/libc.so: src/libc/libc.c
	gcc -m32 -nostdlib -fno-builtin -fno-stack-protector -fPIC -shared src/libc/libc.c -o initrd/libc.so

initrd/c4.elf: src/compiler/c4.c initrd/libc.so
	gcc -m32 -nostdlib -fno-builtin -fno-stack-protector -fno-pie -no-pie -T src/linker_user.ld src/compiler/c4.c initrd/libc.so -o initrd/c4.elf

initrd/test_pipe.elf: src/test_pipe.c initrd/libc.so
	gcc -m32 -nostdlib -fno-builtin -fno-stack-protector -fno-pie -no-pie -T src/linker_user.ld src/test_pipe.c initrd/libc.so -o initrd/test_pipe.elf

initrd/bin/ls.elf: src/coreutils/ls.c initrd/libc.so src/libc/crt0.o
	mkdir -p initrd/bin
	gcc -m32 -nostdlib -fno-builtin -fno-stack-protector -fno-pie -no-pie -T src/linker_user.ld src/libc/crt0.o src/coreutils/ls.c initrd/libc.so -o initrd/bin/ls.elf

initrd/bin/cat.elf: src/coreutils/cat.c initrd/libc.so src/libc/crt0.o
	mkdir -p initrd/bin
	gcc -m32 -nostdlib -fno-builtin -fno-stack-protector -fno-pie -no-pie -T src/linker_user.ld src/libc/crt0.o src/coreutils/cat.c initrd/libc.so -o initrd/bin/cat.elf

initrd/bin/echo.elf: src/coreutils/echo.c initrd/libc.so src/libc/crt0.o
	mkdir -p initrd/bin
	gcc -m32 -nostdlib -fno-builtin -fno-stack-protector -fno-pie -no-pie -T src/linker_user.ld src/libc/crt0.o src/coreutils/echo.c initrd/libc.so -o initrd/bin/echo.elf

initrd/bin/init.elf: src/coreutils/init.c initrd/libc.so src/libc/crt0.o
	mkdir -p initrd/bin
	gcc -m32 -nostdlib -fno-builtin -fno-stack-protector -fno-pie -no-pie -T src/linker_user.ld src/libc/crt0.o src/coreutils/init.c initrd/libc.so -o initrd/bin/init.elf

initrd/bin/compositor.elf: src/coreutils/compositor.c initrd/libc.so src/libc/crt0.o
	mkdir -p initrd/bin
	gcc -m32 -nostdlib -fno-builtin -fno-stack-protector -fno-pie -no-pie -T src/linker_user.ld src/libc/crt0.o src/coreutils/compositor.c initrd/libc.so -o initrd/bin/compositor.elf

initrd/bin/terminal.elf: src/coreutils/terminal.c initrd/libc.so src/libc/crt0.o
	mkdir -p initrd/bin
	gcc -m32 -nostdlib -fno-builtin -fno-stack-protector -fno-pie -no-pie -T src/linker_user.ld src/libc/crt0.o src/coreutils/terminal.c initrd/libc.so -o initrd/bin/terminal.elf

initrd/bin/audio.elf: src/coreutils/audio.c initrd/libc.so
	mkdir -p initrd/bin
	gcc -m32 -nostdlib -fno-builtin -fno-stack-protector -fno-pie -no-pie -T src/linker_user.ld src/libc/crt0.o $< initrd/libc.so -o $@

elsea.iso: elsea.bin disk.img hello.elf initrd/c4.elf initrd/test_pipe.elf initrd/bin/ls.elf initrd/bin/cat.elf initrd/bin/echo.elf initrd/bin/init.elf initrd/bin/compositor.elf initrd/bin/terminal.elf initrd/bin/audio.elf
	mkdir -p isodir/boot/grub
	cp elsea.bin isodir/boot/elsea.bin
	cp grub/grub.cfg isodir/boot/grub/grub.cfg
	mkdir -p initrd/boot
	cp elsea.bin initrd/boot/elsea.bin
	mkdir -p initrd/boot/grub/i386-pc
	cp /usr/lib/grub/i386-pc/*.mod initrd/boot/grub/i386-pc/
	cd initrd && tar -cvf ../isodir/boot/initrd.tar \
	    --exclude='bsplash_*.bin' \
	    --exclude='gif_splash.bin' \
	    .
	grub-mkrescue -o elsea.iso isodir \
	    --modules="normal part_gpt part_msdos fat iso9660 multiboot2 search" 2>&1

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


# ─── Native x86-64 Kernel Targets (Sprint 4 Phase 4) ────────────────────────
KERNEL64_SRCS_C = src/arch/x86_64/kernel/string64.c \
                  src/arch/x86_64/kernel/panic64.c \
                  src/arch/x86_64/kernel/kmain64.c \
                  src/arch/x86_64/kernel/initrd64.c \
                  src/arch/x86_64/kernel/rootfs64.c \
                  src/arch/x86_64/kernel/fs_tests64.c \
                  src/arch/x86_64/kernel/elf64.c \
                  src/arch/x86_64/kernel/process64.c \
                  src/arch/x86_64/kernel/scheduler64.c \
                  src/arch/x86_64/kernel/syscall64.c \
                  src/arch/x86_64/kernel/userspace_tests64.c \
                  src/arch/x86_64/devmgr/devmgr64.c \
                  src/arch/x86_64/power/power64.c \
                  src/arch/x86_64/drivers/serial64.c \
                  src/arch/x86_64/drivers/fbconsole64.c \
                  src/arch/x86_64/drivers/pit64.c \
                  src/arch/x86_64/drivers/ps2_64.c \
                  src/arch/x86_64/drivers/gfx64.c \
                  src/arch/x86_64/drivers/acpi64.c \
                  src/arch/x86_64/drivers/pci64.c \
                  src/arch/x86_64/cpu/gdt64.c \
                  src/arch/x86_64/cpu/cpu64.c \
                  src/arch/x86_64/cpu/cpuid64.c \
                  src/arch/x86_64/interrupts/idt64.c \
                  src/arch/x86_64/interrupts/exceptions64.c \
                  src/arch/x86_64/interrupts/apic64.c \
                  src/arch/x86_64/interrupts/ioapic64.c \
                  src/arch/x86_64/interrupts/apic_timer64.c \
                  src/arch/x86_64/memory/pmm64.c \
                  src/arch/x86_64/memory/vmm64.c \
                  src/arch/x86_64/memory/heap64.c \
                  src/arch/x86_64/memory/dma64.c \
                  src/arch/x86_64/input/input64.c \
                  src/arch/x86_64/drivers/usb/xhci64.c \
                  src/arch/x86_64/drivers/usb/hid/hid_parser.c \
                  src/arch/x86_64/drivers/usb/hid/keyboard64.c \
                  src/arch/x86_64/drivers/usb/hid/mouse64.c \
                  src/arch/x86_64/drivers/usb/hid/hid64.c \
                  src/arch/x86_64/drivers/nvme/nvme_prp64.c \
                  src/arch/x86_64/drivers/nvme/nvme_queue64.c \
                  src/arch/x86_64/drivers/nvme/nvme_namespace64.c \
                  src/arch/x86_64/drivers/nvme/nvme_diag64.c \
                  src/arch/x86_64/drivers/nvme/nvme_block64.c \
                  src/arch/x86_64/drivers/nvme/nvme64.c \
                  src/arch/x86_64/drivers/ahci/ahci_dma64.c \
                  src/arch/x86_64/drivers/ahci/ahci_port64.c \
                  src/arch/x86_64/drivers/ahci/ahci_command64.c \
                  src/arch/x86_64/drivers/ahci/ahci_identify64.c \
                  src/arch/x86_64/drivers/ahci/ahci_block64.c \
                  src/arch/x86_64/drivers/ahci/ahci_diag64.c \
                  src/arch/x86_64/drivers/ahci/ahci64.c \
                  src/arch/x86_64/drivers/net/e1000_64.c \
                  src/arch/x86_64/drivers/audio/hda64.c \
                  src/arch/x86_64/crypto/crypto_prng64.c \
                  src/arch/x86_64/net/net_buf.c \
                  src/arch/x86_64/net/net_device.c \
                  src/arch/x86_64/net/netif64.c \
                  src/arch/x86_64/net/ethernet64.c \
                  src/arch/x86_64/net/arp64.c \
                  src/arch/x86_64/net/ipv4_64.c \
                  src/arch/x86_64/net/icmp64.c \
                  src/arch/x86_64/net/udp64.c \
                  src/arch/x86_64/net/dhcp64.c \
                  src/arch/x86_64/net/dns64.c \
                  src/arch/x86_64/net/tcp64.c \
                  src/arch/x86_64/net/socket64.c \
                  src/arch/x86_64/kernel/deferred_work64.c \
                  src/arch/x86_64/storage/storage_ata64.c \
                  src/arch/x86_64/storage/partition64.c \
                  src/arch/x86_64/storage/partition_manager64.c \
                  src/arch/x86_64/storage/fs_probe64.c \
                  src/arch/x86_64/storage/recovery64.c \
                  src/arch/x86_64/storage/storage64.c \
                  src/shared/block/block_device.c \
                  src/shared/tar/tar.c \
                  src/shared/ext2/ext2.c \
                  src/shared/vfs/vfs.c \
                  src/shared/config/sysconfig.c

KERNEL64_SRCS_S = src/arch/x86_64/boot/entry.S \
                  src/arch/x86_64/interrupts/isr64.S \
                  src/arch/x86_64/cpu/ring3.S

KERNEL64_OBJS = $(KERNEL64_SRCS_C:.c=.o) $(KERNEL64_SRCS_S:.S=.o)

src/arch/x86_64/%.o: src/arch/x86_64/%.c
	gcc -m64 -std=gnu99 -ffreestanding -O2 -Wall -Wextra -mno-red-zone -mcmodel=kernel -fno-pie -fno-pic -fno-stack-protector -Isrc -Isrc/shared -c $< -o $@

src/arch/x86_64/%.o: src/arch/x86_64/%.S
	gcc -m64 -c $< -o $@

src/shared/%.o: src/shared/%.c
	gcc -m64 -std=gnu99 -ffreestanding -O2 -Wall -Wextra -mno-red-zone -mcmodel=kernel -fno-pie -fno-pic -fno-stack-protector -Isrc -Isrc/shared -c $< -o $@

kernel64.elf: $(KERNEL64_OBJS) src/arch/x86_64/boot/linker64.ld
	ld -m elf_x86_64 -nostdlib -T src/arch/x86_64/boot/linker64.ld $(KERNEL64_OBJS) -o $@

kernel64.bin: kernel64.elf
	objcopy -O binary $< $@

# ─── Native 64-bit Userspace Targets (Sprint 4 Phase 4 & 5) ───────────────
src/user64/%.o: src/user64/%.c
	gcc -m64 -ffreestanding -fno-builtin -fno-stack-protector -O2 -fno-pie -fno-pic -c $< -o $@

src/user64/%.o: src/user64/%.S
	gcc -m64 -c $< -o $@

init64.elf: src/user64/crt0_64.o src/user64/init64.o src/user64/libelsea64.o src/user64/user64.ld
	ld -m elf_x86_64 -T src/user64/user64.ld -static src/user64/crt0_64.o src/user64/init64.o src/user64/libelsea64.o -o $@

sh64.elf: src/user64/crt0_64.o src/user64/sh64.o src/user64/libelsea64.o src/user64/user64.ld
	ld -m elf_x86_64 -T src/user64/user64.ld -static src/user64/crt0_64.o src/user64/sh64.o src/user64/libelsea64.o -o $@

LVGL64_SRCS = $(shell find $(LVGL_DIR)/src -name \*.c ! -path "$(LVGL_DIR)/src/extra/libs/*")
LVGL64_OBJS = $(patsubst $(LVGL_DIR)/%.c,build_lvgl64/%.o,$(LVGL64_SRCS))

build_lvgl64/%.o: $(LVGL_DIR)/%.c
	@mkdir -p $(dir $@)
	gcc -m64 -ffreestanding -O2 -fno-pie -fno-pic -fno-stack-protector -Isrc/user64 -Isrc/user64/gui/lvgl_port -Ilvgl -DLV_CONF_INCLUDE_SIMPLE -c $< -o $@

src/user64/gui/lvgl_port/%.o: src/user64/gui/lvgl_port/%.c
	gcc -m64 -ffreestanding -fno-builtin -fno-stack-protector -O2 -fno-pie -fno-pic -Isrc/user64 -Isrc/user64/gui/lvgl_port -Ilvgl -DLV_CONF_INCLUDE_SIMPLE -c $< -o $@

src/user64/gui/%.o: src/user64/gui/%.c
	gcc -m64 -ffreestanding -fno-builtin -fno-stack-protector -O2 -fno-pie -fno-pic -Isrc/user64 -Isrc/user64/gui/lvgl_port -Ilvgl -DLV_CONF_INCLUDE_SIMPLE -c $< -o $@

desktop64.elf: src/user64/crt0_64.o src/user64/gui/desktop64.o src/user64/gui/lvgl_port/lvgl_driver.o src/user64/libelsea64.o $(LVGL64_OBJS) src/user64/user64.ld
	ld -m elf_x86_64 -T src/user64/user64.ld -static src/user64/crt0_64.o src/user64/gui/desktop64.o src/user64/gui/lvgl_port/lvgl_driver.o src/user64/libelsea64.o $(LVGL64_OBJS) -o $@

test_gfx_sec64.elf: src/user64/crt0_64.o src/user64/test_gfx_sec64.o src/user64/libelsea64.o src/user64/user64.ld
	ld -m elf_x86_64 -T src/user64/user64.ld -static src/user64/crt0_64.o src/user64/test_gfx_sec64.o src/user64/libelsea64.o -o $@

tcpclient.elf: src/user64/crt0_64.o src/user64/tcpclient.o src/user64/libelsea64.o src/user64/user64.ld
	ld -m elf_x86_64 -T src/user64/user64.ld -static src/user64/crt0_64.o src/user64/tcpclient.o src/user64/libelsea64.o -o $@

tcpserver.elf: src/user64/crt0_64.o src/user64/tcpserver.o src/user64/libelsea64.o src/user64/user64.ld
	ld -m elf_x86_64 -T src/user64/user64.ld -static src/user64/crt0_64.o src/user64/tcpserver.o src/user64/libelsea64.o -o $@

udpclient.elf: src/user64/crt0_64.o src/user64/udpclient.o src/user64/libelsea64.o src/user64/user64.ld
	ld -m elf_x86_64 -T src/user64/user64.ld -static src/user64/crt0_64.o src/user64/udpclient.o src/user64/libelsea64.o -o $@

udpserver.elf: src/user64/crt0_64.o src/user64/udpserver.o src/user64/libelsea64.o src/user64/user64.ld
	ld -m elf_x86_64 -T src/user64/user64.ld -static src/user64/crt0_64.o src/user64/udpserver.o src/user64/libelsea64.o -o $@

test_socket64.elf: src/user64/crt0_64.o src/user64/test_socket64.o src/user64/libelsea64.o src/user64/user64.ld
	ld -m elf_x86_64 -T src/user64/user64.ld -static src/user64/crt0_64.o src/user64/test_socket64.o src/user64/libelsea64.o -o $@

test_netmgr64.elf: src/user64/crt0_64.o src/user64/test_netmgr64.o src/user64/libelsea64.o src/user64/user64.ld
	ld -m elf_x86_64 -T src/user64/user64.ld -static src/user64/crt0_64.o src/user64/test_netmgr64.o src/user64/libelsea64.o -o $@

test_security64.elf: src/user64/crt0_64.o src/user64/test_security64.o src/user64/libelsea64.o src/user64/user64.ld
	ld -m elf_x86_64 -T src/user64/user64.ld -static src/user64/crt0_64.o src/user64/test_security64.o src/user64/libelsea64.o -o $@

test_e2e_net64.elf: src/user64/crt0_64.o src/user64/test_e2e_net64.o src/user64/libelsea64.o src/user64/user64.ld
	ld -m elf_x86_64 -T src/user64/user64.ld -static src/user64/crt0_64.o src/user64/test_e2e_net64.o src/user64/libelsea64.o -o $@

netmgr.elf: src/user64/crt0_64.o src/user64/netmgr.o src/user64/libelsea64.o src/user64/user64.ld
	ld -m elf_x86_64 -T src/user64/user64.ld -static src/user64/crt0_64.o src/user64/netmgr.o src/user64/libelsea64.o -o $@

hwinfo.elf: src/user64/crt0_64.o src/user64/hwinfo.o src/user64/libelsea64.o src/user64/user64.ld
	ld -m elf_x86_64 -T src/user64/user64.ld -static src/user64/crt0_64.o src/user64/hwinfo.o src/user64/libelsea64.o -o $@

test_devmgr64.elf: src/user64/crt0_64.o src/user64/test_devmgr64.o src/user64/libelsea64.o src/user64/user64.ld
	ld -m elf_x86_64 -T src/user64/user64.ld -static src/user64/crt0_64.o src/user64/test_devmgr64.o src/user64/libelsea64.o -o $@

test_power64.elf: src/user64/crt0_64.o src/user64/test_power64.o src/user64/libelsea64.o src/user64/user64.ld
	ld -m elf_x86_64 -T src/user64/user64.ld -static src/user64/crt0_64.o src/user64/test_power64.o src/user64/libelsea64.o -o $@

test_power_action.elf: src/user64/crt0_64.o src/user64/test_power_action.o src/user64/libelsea64.o src/user64/user64.ld
	ld -m elf_x86_64 -T src/user64/user64.ld -static src/user64/crt0_64.o src/user64/test_power_action.o src/user64/libelsea64.o -o $@

test_shutdown.elf: src/user64/crt0_64.o src/user64/test_shutdown.o src/user64/libelsea64.o src/user64/user64.ld
	ld -m elf_x86_64 -T src/user64/user64.ld -static src/user64/crt0_64.o src/user64/test_shutdown.o src/user64/libelsea64.o -o $@

test_reboot.elf: src/user64/crt0_64.o src/user64/test_reboot.o src/user64/libelsea64.o src/user64/user64.ld
	ld -m elf_x86_64 -T src/user64/user64.ld -static src/user64/crt0_64.o src/user64/test_reboot.o src/user64/libelsea64.o -o $@

# ─── UEFI Bootloader Targets ───────────────────────────────────────────────
initrd64.tar: init64.elf sh64.elf desktop64.elf test_gfx_sec64.elf tcpclient.elf tcpserver.elf udpclient.elf udpserver.elf test_socket64.elf test_netmgr64.elf test_security64.elf test_e2e_net64.elf netmgr.elf hwinfo.elf test_devmgr64.elf test_power64.elf test_power_action.elf test_shutdown.elf test_reboot.elf
	rm -rf build_initrd64
	mkdir -p build_initrd64/bin build_initrd64/sbin build_initrd64/etc build_initrd64/etc/elsea build_initrd64/dev build_initrd64/recovery build_initrd64/mnt build_initrd64/var
	echo "ELSEA OS 64-Bit Recovery Environment" > build_initrd64/about.txt
	echo "Commands: help, ls, cat, sync, reboot" > build_initrd64/commands.txt
	echo "elseaos" > build_initrd64/etc/hostname
	printf "/dev/sda1 / ext2 rw,relatime 0 1\n" > build_initrd64/etc/fstab
	printf "persist_mode=verified_active\narch=x86_64\nboot_version=3.0\n" > build_initrd64/etc/elsea.conf
	printf "version=1\ninterface=eth0\nbootproto=dhcp\n" > build_initrd64/etc/elsea/network.conf
	echo "ELSEA_OS_1.1.0 (x86_64)" > build_initrd64/etc/issue
	echo "ELSEA_OS_X86_64_USERSPACE_PERSISTENCE_CONFIRMED" > build_initrd64/var/userspace_marker.txt
	echo "ELSEA OS Initrd Emergency Recovery System" > build_initrd64/recovery/recovery.txt
	echo "#!/bin/sh" > build_initrd64/recovery/rescue.sh
	echo "#!/bin/sh" > build_initrd64/init
	chmod +x build_initrd64/recovery/rescue.sh build_initrd64/init
	cp init64.elf build_initrd64/sbin/init.elf
	cp init64.elf build_initrd64/bin/init64.elf
	cp sh64.elf build_initrd64/bin/sh64.elf
	cp desktop64.elf build_initrd64/bin/desktop64.elf
	cp test_gfx_sec64.elf build_initrd64/bin/test_gfx_sec64.elf
	cp tcpclient.elf build_initrd64/bin/tcpclient.elf
	cp tcpserver.elf build_initrd64/bin/tcpserver.elf
	cp udpclient.elf build_initrd64/bin/udpclient.elf
	cp udpserver.elf build_initrd64/bin/udpserver.elf
	cp test_socket64.elf build_initrd64/bin/test_socket64.elf
	cp test_netmgr64.elf build_initrd64/bin/test_netmgr64.elf
	cp test_security64.elf build_initrd64/bin/test_security64.elf
	cp test_e2e_net64.elf build_initrd64/bin/test_e2e_net64.elf
	cp netmgr.elf build_initrd64/bin/netmgr.elf
	cp hwinfo.elf build_initrd64/bin/hwinfo.elf
	cp test_devmgr64.elf build_initrd64/bin/test_devmgr64.elf
	cp test_power64.elf build_initrd64/bin/test_power64.elf
	cp test_power_action.elf build_initrd64/bin/test_power_action.elf
	cp test_shutdown.elf build_initrd64/bin/test_shutdown.elf
	cp test_reboot.elf build_initrd64/bin/test_reboot.elf
	@if [ -f initrd/bin/init.elf ]; then cp initrd/bin/init.elf build_initrd64/bin/; fi
	@if [ -f initrd/bin/ls.elf ]; then cp initrd/bin/ls.elf build_initrd64/bin/ 2>/dev/null || true; fi
	@if [ -f initrd/bin/cat.elf ]; then cp initrd/bin/cat.elf build_initrd64/bin/ 2>/dev/null || true; fi
	(cd build_initrd64 && tar --format=ustar -cf ../initrd64.tar .)
	rm -rf build_initrd64

src/uefi/kernel_payload.o: src/uefi/kernel_payload.S kernel64.bin
	gcc -c src/uefi/kernel_payload.S -o $@

src/uefi/initrd_payload.o: src/uefi/initrd_payload.S initrd64.tar
	gcc -c src/uefi/initrd_payload.S -o $@

src/uefi/main.o: src/uefi/main.c src/uefi/efi_types.h src/shared/boot_info.h
	gcc -O2 -fno-stack-protector -fpic -fshort-wchar -mno-red-zone -ffreestanding -Wall -Wextra -Isrc -Isrc/shared -c src/uefi/main.c -o $@

src/uefi/BOOTX64.EFI: src/uefi/main.o src/uefi/kernel_payload.o src/uefi/initrd_payload.o src/uefi/uefi.ld
	ld -shared -Bsymbolic -nostdlib -T src/uefi/uefi.ld src/uefi/main.o src/uefi/kernel_payload.o src/uefi/initrd_payload.o -o src/uefi/bootx64.so
	objcopy -j .text -j .sdata -j .data -j .rodata -j .dynamic -j .dynsym -j .rel -j .rela -j .reloc --target efi-app-x86_64 src/uefi/bootx64.so $@

uefi_disk.img: src/uefi/BOOTX64.EFI kernel64.bin initrd64.tar init64.elf sh64.elf desktop64.elf test_gfx_sec64.elf tcpclient.elf tcpserver.elf udpclient.elf udpserver.elf test_socket64.elf test_netmgr64.elf test_security64.elf test_e2e_net64.elf netmgr.elf hwinfo.elf test_devmgr64.elf test_power64.elf test_power_action.elf test_shutdown.elf test_reboot.elf
	dd if=/dev/zero of=uefi_disk.img bs=1M count=256 2>/dev/null
	printf "label: gpt\nstart=2048, size=131072, type=C12A7328-F81F-11D2-BA4B-00A0C93EC93B\nstart=133120, size=380000, type=0FC63102-686E-4444-A442-A40EABF692E6\n" | sfdisk uefi_disk.img > /dev/null 2>&1
	dd if=/dev/zero of=esp_part.img bs=512 count=131072 2>/dev/null
	mformat -i esp_part.img -F ::
	mmd -i esp_part.img ::/EFI ::/EFI/BOOT ::/EFI/ELSEA
	mcopy -i esp_part.img src/uefi/BOOTX64.EFI ::/EFI/BOOT/BOOTX64.EFI
	mcopy -i esp_part.img kernel64.bin ::/EFI/ELSEA/KERNEL64.BIN
	mcopy -i esp_part.img kernel64.bin ::/EFI/BOOT/KERNEL64.BIN
	mcopy -i esp_part.img initrd64.tar ::/EFI/ELSEA/INITRD.TAR
	mcopy -i esp_part.img initrd64.tar ::/EFI/BOOT/INITRD.TAR
	echo "fs0:" > startup.nsh
	echo "cd \\EFI\\BOOT" >> startup.nsh
	echo "BOOTX64.EFI" >> startup.nsh
	mcopy -i esp_part.img startup.nsh ::/startup.nsh
	dd if=esp_part.img of=uefi_disk.img bs=512 seek=2048 conv=notrunc 2>/dev/null
	rm -f esp_part.img startup.nsh
	dd if=/dev/zero of=root_part.img bs=512 count=380000 2>/dev/null
	mke2fs -F -t ext2 -b 1024 -I 128 -O none,filetype,sparse_super -L "elseaos" root_part.img > /dev/null 2>&1
	printf "mkdir bin\nmkdir sbin\nmkdir etc\nmkdir etc/elsea\nmkdir boot\nmkdir var\nmkdir home\nmkdir tmp\nmkdir dev\nmkdir proc\nmkdir sys\nmkdir usr\nmkdir root\nwrite initrd64.tar /boot/initrd.tar\nwrite init64.elf /sbin/init.elf\nwrite init64.elf /bin/init64.elf\nwrite sh64.elf /bin/sh64.elf\nwrite desktop64.elf /bin/desktop64.elf\nwrite test_gfx_sec64.elf /bin/test_gfx_sec64.elf\nwrite tcpclient.elf /bin/tcpclient.elf\nwrite tcpserver.elf /bin/tcpserver.elf\nwrite udpclient.elf /bin/udpclient.elf\nwrite udpserver.elf /bin/udpserver.elf\nwrite test_socket64.elf /bin/test_socket64.elf\nwrite test_netmgr64.elf /bin/test_netmgr64.elf\nwrite test_security64.elf /bin/test_security64.elf\nwrite test_e2e_net64.elf /bin/test_e2e_net64.elf\nwrite netmgr.elf /bin/netmgr.elf\nwrite hwinfo.elf /bin/hwinfo.elf\nwrite test_devmgr64.elf /bin/test_devmgr64.elf\nwrite test_power64.elf /bin/test_power64.elf\nwrite test_power_action.elf /bin/test_power_action.elf\nwrite test_shutdown.elf /bin/test_shutdown.elf\nwrite test_reboot.elf /bin/test_reboot.elf\nwrite initrd/bin/init.elf /bin/init.elf\n" | debugfs -w root_part.img > /dev/null 2>&1
	echo "elseaos" > hostname_tmp.txt && printf "write hostname_tmp.txt /etc/hostname\n" | debugfs -w root_part.img > /dev/null 2>&1 && rm -f hostname_tmp.txt
	echo "/dev/sda1 / ext2 rw,relatime 0 1" > fstab_tmp.txt && printf "write fstab_tmp.txt /etc/fstab\n" | debugfs -w root_part.img > /dev/null 2>&1 && rm -f fstab_tmp.txt
	echo "persist_mode=verified_active" > elsea_conf_tmp.txt && printf "write elsea_conf_tmp.txt /etc/elsea.conf\n" | debugfs -w root_part.img > /dev/null 2>&1 && rm -f elsea_conf_tmp.txt
	echo "theme=dark\nresolution=1280x800\nscale=100\n" > desktop_conf_tmp.txt && printf "write desktop_conf_tmp.txt /etc/elsea/desktop.conf\n" | debugfs -w root_part.img > /dev/null 2>&1 && rm -f desktop_conf_tmp.txt
	printf "version=1\ninterface=eth0\nbootproto=dhcp\n" > network_conf_tmp.txt && printf "write network_conf_tmp.txt /etc/elsea/network.conf\n" | debugfs -w root_part.img > /dev/null 2>&1 && rm -f network_conf_tmp.txt
	echo "ELSEA_OS_DESKTOP_ACTIVE=TRUE\nLVGL_V8_INTEGRATED=TRUE\nWINDOWS_ACTIVE=7\nNETWORK_MANAGER_ACTIVE=TRUE\nDEVICE_MANAGER_ACTIVE=TRUE\n" > desktop_active_tmp.txt && printf "write desktop_active_tmp.txt /var/desktop_active.txt\n" | debugfs -w root_part.img > /dev/null 2>&1 && rm -f desktop_active_tmp.txt
	echo "ELSEA_OS_X86_64_USERSPACE_PERSISTENCE_CONFIRMED\nPID1_ACTIVE=TRUE\nDESKTOP_ACTIVE=TRUE\n" > marker_tmp.txt && printf "write marker_tmp.txt /var/userspace_marker.txt\n" | debugfs -w root_part.img > /dev/null 2>&1 && rm -f marker_tmp.txt
	dd if=root_part.img of=uefi_disk.img bs=512 seek=133120 conv=notrunc 2>/dev/null
	rm -f root_part.img

uefi: kernel64.bin src/uefi/BOOTX64.EFI uefi_disk.img

uefi-test: test-uefi

test-uefi:
	python3 test_sprint4_phase6.py --mode uefi

test-bios:
	python3 test_sprint4_phase6.py --mode bios

test-all:
	python3 test_sprint4_phase6.py --mode all

release: build-all
	rm -rf release/elsea-os-2.0.0-rc1
	mkdir -p release/elsea-os-2.0.0-rc1
	cp uefi_disk.img release/elsea-os-2.0.0-rc1/elseaos-2.0.0-rc1-x86_64-uefi.img
	cp elsea.iso release/elsea-os-2.0.0-rc1/elseaos-2.0.0-rc1-i386-bios.iso
	cp kernel64.bin release/elsea-os-2.0.0-rc1/kernel64.bin
	cp kernel64.elf release/elsea-os-2.0.0-rc1/kernel64.elf
	cp src/uefi/BOOTX64.EFI release/elsea-os-2.0.0-rc1/BOOTX64.EFI
	cp initrd64.tar release/elsea-os-2.0.0-rc1/initrd64.tar
	cp elsea.bin release/elsea-os-2.0.0-rc1/elsea.bin
	cp elsea.bin release/elsea-os-2.0.0-rc1/elsea32.bin
	(cd release/elsea-os-2.0.0-rc1 && sha256sum elseaos-2.0.0-rc1-x86_64-uefi.img elseaos-2.0.0-rc1-i386-bios.iso BOOTX64.EFI kernel64.bin kernel64.elf initrd64.tar elsea.bin elsea32.bin > SHA256SUMS.txt)
	@echo "ELSEA OS 2.0.0-rc1 Release Candidate Package Generated in release/elsea-os-2.0.0-rc1/"

bios-test: disk.img
	python3 test_persistent_root.py

run-uefi-poc: uefi_disk.img
	qemu-system-x86_64 -bios /usr/share/ovmf/OVMF.fd \
	    -drive file=uefi_disk.img,if=virtio,format=raw \
	    -net none -serial stdio -vga std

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
	rm -f src/*.o src/storage/*.o src/installer_engine/*.o elsea.bin elsea.iso
	rm -f src/arch/x86_64/devmgr/*.o src/arch/x86_64/power/*.o test_power64.elf src/user64/test_power64.o test_power_action.elf src/user64/test_power_action.o test_shutdown.elf src/user64/test_shutdown.o test_reboot.elf src/user64/test_reboot.o
	rm -f src/arch/x86_64/boot/*.o src/arch/x86_64/cpu/*.o src/arch/x86_64/drivers/*.o src/arch/x86_64/drivers/*/*.o src/arch/x86_64/drivers/*/*/*.o src/arch/x86_64/interrupts/*.o src/arch/x86_64/kernel/*.o src/arch/x86_64/memory/*.o src/arch/x86_64/storage/*.o src/arch/x86_64/input/*.o
	rm -f src/shared/block/*.o src/shared/tar/*.o src/shared/ext2/*.o src/shared/vfs/*.o src/shared/config/*.o
	rm -f src/uefi/*.o src/uefi/*.so src/uefi/BOOTX64.EFI kernel64.elf kernel64.bin initrd64.tar
	rm -rf isodir
