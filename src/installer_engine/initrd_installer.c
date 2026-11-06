#include "initrd_installer.h"
#include "filesystem_installer.h"
#include "installer_engine.h"
#include "tar.h"
#include "string.h"
#include "stdio.h"

static uint32_t s_initrd_file_ino = 0;
static uint32_t s_bin_dir_ino     = 0;
static uint32_t s_etc_dir_ino     = 0;

int initrd_installer_init(void) {
    s_initrd_file_ino = 0;
    s_bin_dir_ino = 0;
    s_etc_dir_ino = 0;
    return 0;
}

int initrd_installer_create_root_tree(storage_device_t* dev, uint32_t start_lba) {
    if (!dev) return STORAGE_ERR_INVALID;

    const char* root_dirs[] = {
        "boot", "bin", "sbin", "etc", "dev", "proc",
        "sys", "tmp", "var", "home", "root", "usr", "lost+found"
    };

    for (size_t i = 0; i < sizeof(root_dirs)/sizeof(root_dirs[0]); i++) {
        uint32_t dir_ino = 0;
        int r = filesystem_installer_create_dir(dev, start_lba, 2, root_dirs[i], &dir_ino);
        if (r != STORAGE_OK) {
            installer_log("[ROOTFS ERR] Failed to create /%s: %d", root_dirs[i], r);
            return r;
        }
        if (strcmp(root_dirs[i], "bin") == 0) s_bin_dir_ino = dir_ino;
        if (strcmp(root_dirs[i], "etc") == 0) s_etc_dir_ino = dir_ino;
    }

    /* Subdirectories */
    uint32_t sub_ino = 0;
    uint32_t boot_ino = 0;
    filesystem_installer_lookup(dev, start_lba, 2, "boot", &boot_ino);
    if (boot_ino) {
        filesystem_installer_create_dir(dev, start_lba, boot_ino, "grub", &sub_ino);
        filesystem_installer_create_dir(dev, start_lba, boot_ino, "kernel", &sub_ino);
    }

    uint32_t var_ino = 0;
    filesystem_installer_lookup(dev, start_lba, 2, "var", &var_ino);
    if (var_ino) {
        filesystem_installer_create_dir(dev, start_lba, var_ino, "log", &sub_ino);
        filesystem_installer_create_dir(dev, start_lba, var_ino, "cache", &sub_ino);
    }

    uint32_t usr_ino = 0;
    filesystem_installer_lookup(dev, start_lba, 2, "usr", &usr_ino);
    if (usr_ino) {
        filesystem_installer_create_dir(dev, start_lba, usr_ino, "bin", &sub_ino);
        filesystem_installer_create_dir(dev, start_lba, usr_ino, "lib", &sub_ino);
        filesystem_installer_create_dir(dev, start_lba, usr_ino, "share", &sub_ino);
    }

    installer_log("[ROOTFS] Destination VFS hierarchy created (/boot, /bin, /etc, /usr, /var).");
    return STORAGE_OK;
}

int initrd_installer_write_configs(storage_device_t* dev, uint32_t start_lba) {
    if (!dev) return STORAGE_ERR_INVALID;

    uint32_t etc_ino = 0;
    if (filesystem_installer_lookup(dev, start_lba, 2, "etc", &etc_ino) != STORAGE_OK) {
        return STORAGE_ERR_INVALID;
    }

    /* 1. /etc/hostname */
    uint32_t h_ino = 0;
    const char* hostname = "elseaos\n";
    filesystem_installer_create_file(dev, start_lba, etc_ino, "hostname", 0644, &h_ino);
    filesystem_installer_write_file_data(dev, start_lba, h_ino, 0, hostname, (uint32_t)strlen(hostname));

    /* 2. /etc/fstab */
    uint32_t f_ino = 0;
    const char* fstab = "/dev/sda1   /       ext2    defaults    0   1\n";
    filesystem_installer_create_file(dev, start_lba, etc_ino, "fstab", 0644, &f_ino);
    filesystem_installer_write_file_data(dev, start_lba, f_ino, 0, fstab, (uint32_t)strlen(fstab));

    /* 3. /etc/elsea.conf */
    uint32_t c_ino = 0;
    const char* conf = "VERSION=2.0\nARCH=i386\nUI=lvgl8\nAI_RUNTIME=local\nPRIVACY_TELEMETRY=0\n";
    filesystem_installer_create_file(dev, start_lba, etc_ino, "elsea.conf", 0644, &c_ino);
    filesystem_installer_write_file_data(dev, start_lba, c_ino, 0, conf, (uint32_t)strlen(conf));

    /* 4. /etc/motd */
    uint32_t m_ino = 0;
    const char* motd = "Welcome to ElseaOS 2.0!\n";
    filesystem_installer_create_file(dev, start_lba, etc_ino, "motd", 0644, &m_ino);
    filesystem_installer_write_file_data(dev, start_lba, m_ino, 0, motd, (uint32_t)strlen(motd));

    /* 5. /boot/grub/grub.cfg */
    uint32_t boot_ino = 0;
    uint32_t grub_ino = 0;
    if (filesystem_installer_lookup(dev, start_lba, 2, "boot", &boot_ino) == STORAGE_OK) {
        if (filesystem_installer_lookup(dev, start_lba, boot_ino, "grub", &grub_ino) == STORAGE_OK) {
            uint32_t gcfg_ino = 0;
            const char* grub_cfg =
                "set timeout=1\n"
                "set default=0\n\n"
                "set gfxmode=\"1024x768x32,1280x720x32,auto\"\n"
                "set gfxpayload=keep\n\n"
                "menuentry \"ElseaOS\" {\n"
                "    multiboot2 /boot/elsea.bin\n"
                "    module2    /boot/initrd.tar \"\"\n"
                "    boot\n"
                "}\n";
            filesystem_installer_create_file(dev, start_lba, grub_ino, "grub.cfg", 0644, &gcfg_ino);
            filesystem_installer_write_file_data(dev, start_lba, gcfg_ino, 0, grub_cfg, (uint32_t)strlen(grub_cfg));
        }
    }

    installer_log("[CONFIG] System configurations deployed (/etc/fstab, /etc/hostname, /boot/grub/grub.cfg).");
    return STORAGE_OK;
}

int initrd_installer_copy_step(storage_device_t* dev, uint32_t start_lba, int step_idx, int* out_total_steps) {
    if (!dev) return STORAGE_ERR_INVALID;

    uint32_t initrd_size = tar_get_archive_size();
    uint32_t initrd_addr = tar_get_base_address();
    if (initrd_size == 0 || initrd_addr == 0) return STORAGE_ERR_INVALID;

    uint32_t chunk_size = 4 * 1024 * 1024; /* 4 MB per step */
    int total_steps = (int)((initrd_size + chunk_size - 1) / chunk_size);
    if (total_steps < 1) total_steps = 1;

    if (out_total_steps) *out_total_steps = total_steps;
    if (step_idx < 0 || step_idx >= total_steps) return STORAGE_ERR_INVALID;

    /* Ensure /boot directory and /boot/initrd.tar file exist */
    if (s_initrd_file_ino == 0) {
        uint32_t boot_ino = 0;
        filesystem_installer_lookup(dev, start_lba, 2, "boot", &boot_ino);
        if (!boot_ino) filesystem_installer_create_dir(dev, start_lba, 2, "boot", &boot_ino);
        filesystem_installer_create_file(dev, start_lba, boot_ino, "initrd.tar", 0644, &s_initrd_file_ino);
    }

    uint32_t chunk_off = step_idx * chunk_size;
    if (chunk_off + chunk_size > initrd_size) {
        chunk_size = initrd_size - chunk_off;
    }

    const uint8_t* src = (const uint8_t*)(initrd_addr + chunk_off);
    int res = filesystem_installer_write_file_data(dev, start_lba, s_initrd_file_ino, chunk_off, src, chunk_size);
    if (res != STORAGE_OK) {
        installer_log("[PKG ERR] Failed writing initrd chunk %d: %d", step_idx, res);
        return res;
    }

    installer_log("[PKG] Staged /boot/initrd.tar (%d/%d, %u.%02u MB written)",
                  step_idx + 1, total_steps,
                  (chunk_off + chunk_size) / (1024 * 1024),
                  (((chunk_off + chunk_size) / 1024) % 1024) / 10);

    if (step_idx == total_steps - 1) {
        storage_flush(dev);
    }

    return STORAGE_OK;
}

int initrd_installer_extract_binaries(storage_device_t* dev, uint32_t start_lba) {
    if (!dev) return STORAGE_ERR_INVALID;

    uint32_t bin_ino = 0;
    if (filesystem_installer_lookup(dev, start_lba, 2, "bin", &bin_ino) != STORAGE_OK) {
        return STORAGE_ERR_INVALID;
    }

    /* Extract core application ELFs from initrd */
    const char* bins[] = {
        "bin/init.elf", "bin/terminal.elf", "bin/cat.elf",
        "bin/ls.elf", "bin/echo.elf", "bin/compositor.elf"
    };

    for (size_t i = 0; i < sizeof(bins)/sizeof(bins[0]); i++) {
        size_t fsize = 0;
        const uint8_t* fptr = (const uint8_t*)tar_get_file(bins[i], &fsize);
        if (fptr && fsize > 0) {
            const char* bname = bins[i] + 4; /* strip "bin/" */
            uint32_t app_ino = 0;
            filesystem_installer_create_file(dev, start_lba, bin_ino, bname, 0755, &app_ino);
            filesystem_installer_write_file_data(dev, start_lba, app_ino, 0, fptr, (uint32_t)fsize);
            installer_log("[APP] Installed /bin/%s (%u bytes)", bname, (uint32_t)fsize);
        }
    }

    return STORAGE_OK;
}

int initrd_installer_verify(storage_device_t* dev, uint32_t start_lba) {
    if (!dev) return STORAGE_ERR_INVALID;

    uint32_t boot_ino = 0;
    filesystem_installer_lookup(dev, start_lba, 2, "boot", &boot_ino);
    if (!boot_ino) return -401;

    uint32_t tar_ino = 0;
    filesystem_installer_lookup(dev, start_lba, boot_ino, "initrd.tar", &tar_ino);
    if (!tar_ino) return -402;

    ext2_inode_t ti;
    if (filesystem_installer_read_inode(dev, start_lba, tar_ino, &ti) != STORAGE_OK) return -403;
    if (ti.i_size != tar_get_archive_size()) return -404;

    uint32_t etc_ino = 0;
    filesystem_installer_lookup(dev, start_lba, 2, "etc", &etc_ino);
    if (!etc_ino) return -405;

    uint32_t host_ino = 0;
    filesystem_installer_lookup(dev, start_lba, etc_ino, "hostname", &host_ino);
    if (!host_ino) return -406;

    installer_log("[PAYLOAD OK] Verified /boot/initrd.tar (%u bytes) and core /etc configs.", ti.i_size);
    return STORAGE_OK;
}
