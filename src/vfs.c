#include "vfs.h"
#include "kernel.h"
#include "string.h"
#include "tar.h"
#include "fat16.h"
#include "fat32.h"
#include "ext2.h"
#include "kheap.h"

/* ── Mount table ──────────────────────────────────────────────────────────── */
static vfs_mount_t mounts[VFS_MAX_MOUNTS];
static int         s_is_persistent = 0;

static const char* vfs_type_name(vfs_type_t t) {
    switch (t) {
    case VFS_FAT16:  return "fat16";
    case VFS_FAT32:  return "fat32";
    case VFS_EXT2:   return "ext2";
    case VFS_INITRD: return "initrd";
    case VFS_TMPFS:  return "tmpfs";
    default:         return "unknown";
    }
}

/* ── Open file table ──────────────────────────────────────────────────────── */
#define VFS_MAX_FDS  16
#define VFS_FD_FREE  0
#define VFS_FD_USED  1

typedef struct {
    int        state;       /* VFS_FD_FREE or VFS_FD_USED */
    vfs_type_t fs_type;
    char       path[128];  /* path within the filesystem */
    uint32_t   pos;        /* read position */
    void*      data;       /* buffer or pointer to data */
    uint32_t   size;       /* file size */
    int        allocated;  /* 1 if data was kmalloc'd */
} vfs_fd_t;

static vfs_fd_t open_files[VFS_MAX_FDS];

/* ── Helpers ──────────────────────────────────────────────────────────────── */

static void vfs_normalize_path(const char* in, char* out, size_t out_sz) {
    if (!in || !out || out_sz == 0) return;
    if (in[0] == '/') {
        strncpy(out, in, out_sz - 1);
    } else {
        out[0] = '/';
        strncpy(out + 1, in, out_sz - 2);
    }
    out[out_sz - 1] = '\0';
}

/* Find mount with longest matching prefix */
static vfs_mount_t* vfs_find_mount(const char* path) {
    char norm[256];
    vfs_normalize_path(path, norm, sizeof(norm));

    vfs_mount_t* best = NULL;
    size_t best_len = 0;

    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (!mounts[i].active) continue;
        size_t mplen = strlen(mounts[i].mount_point);
        if (strncmp(norm, mounts[i].mount_point, mplen) == 0) {
            /* If mount_point is "/", it matches everything.
             * Otherwise, the character immediately following the mount point
             * in norm must be '/' or '\0' (exact match or directory boundary). */
            if (mplen == 1 || norm[mplen] == '/' || norm[mplen] == '\0') {
                if (mplen > best_len) {
                    best_len = mplen;
                    best = &mounts[i];
                }
            }
        }
    }
    return best;
}

static const char* vfs_strip_prefix(const char* path, const char* mount_point) {
    size_t mplen = strlen(mount_point);
    const char* rel = path + mplen;
    while (*rel == '/') rel++;
    return rel;
}

/* ── Public API ───────────────────────────────────────────────────────────── */

void vfs_init(void) {
    for (int i = 0; i < VFS_MAX_MOUNTS; i++) mounts[i].active = 0;
    for (int i = 0; i < VFS_MAX_FDS; i++) open_files[i].state = VFS_FD_FREE;
    s_is_persistent = 0;

    /* Auto-mount initrd as initial root "/" */
    vfs_mount("/", VFS_INITRD, VFS_RDONLY);

    /* Probe FAT */
    extern int fat16_init(void);
    if (fat16_init()) {
        vfs_mount("/mnt/fat", VFS_FAT16, 0);
        terminal_printf("[VFS] Mounted FAT16 at /mnt/fat\n");
    } else if (fat32_init()) {
        vfs_mount("/mnt/fat", VFS_FAT32, 0);
        terminal_printf("[VFS] Mounted FAT32 at /mnt/fat\n");
    }

    /* Probe EXT2 */
    ext2_init();
    if (ext2_is_mounted()) {
        vfs_mount("/mnt/ext2", VFS_EXT2, 0);
        terminal_printf("[VFS] Mounted EXT2 at /mnt/ext2\n");
    }
}

int vfs_mount(const char* point, vfs_type_t type, uint32_t flags) {
    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (mounts[i].active && strcmp(mounts[i].mount_point, point) == 0) {
            mounts[i].type = type;
            mounts[i].flags = flags;
            return 0;
        }
    }
    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (!mounts[i].active) {
            strncpy(mounts[i].mount_point, point, 31);
            mounts[i].mount_point[31] = '\0';
            mounts[i].type   = type;
            mounts[i].flags  = flags;
            mounts[i].active = 1;
            return 0;
        }
    }
    return -1;
}

int vfs_unmount(const char* point) {
    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (mounts[i].active && strcmp(mounts[i].mount_point, point) == 0) {
            mounts[i].active = 0;
            return 0;
        }
    }
    return -1;
}

int vfs_switch_root(const char* new_root_point) {
    (void)new_root_point;
    if (s_is_persistent) {
        /* Idempotent transition: persistent root already active */
        return 0;
    }
    if (!ext2_is_mounted()) return -1;

    /* Snapshot current mount table for safe rollback if transition fails */
    vfs_mount_t saved_mounts[VFS_MAX_MOUNTS];
    memcpy(saved_mounts, mounts, sizeof(mounts));

    /* 1. Relocate initial root mount (initrd) to /initrd */
    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (mounts[i].active && strcmp(mounts[i].mount_point, "/") == 0) {
            strcpy(mounts[i].mount_point, "/initrd");
            mounts[i].type = VFS_INITRD;
            mounts[i].flags = VFS_RDONLY;
            terminal_printf("[VFS] Preserving initial RAM disk at /initrd\n");
            break;
        }
    }

    /* 2. Unmount old /mnt/ext2 alias if present */
    vfs_unmount("/mnt/ext2");

    /* 3. Mount EXT2 as new root "/" */
    int r = vfs_mount("/", VFS_EXT2, 0);
    if (r == 0) {
        s_is_persistent = 1;
        terminal_printf("[VFS] Persistent root active: / -> EXT2 (read-write)\n");
        return 0;
    }

    /* Rollback on failure to prevent inconsistent VFS state */
    terminal_printf("[VFS ERR] Failed to mount EXT2 as root; rolling back to initrd\n");
    memcpy(mounts, saved_mounts, sizeof(mounts));
    return -1;
}

int vfs_is_persistent_root(void) {
    return s_is_persistent;
}

int vfs_open(const char* path, int flags) {
    (void)flags;
    char norm[256];
    vfs_normalize_path(path, norm, sizeof(norm));

    vfs_mount_t* mt = vfs_find_mount(norm);
    if (!mt) return -1;

    const char* rel = vfs_strip_prefix(norm, mt->mount_point);

    int fd = -1;
    for (int i = 0; i < VFS_MAX_FDS; i++) {
        if (open_files[i].state == VFS_FD_FREE) { fd = i; break; }
    }
    if (fd < 0) return -1;

    vfs_fd_t* f = &open_files[fd];
    f->fs_type = mt->type;
    strncpy(f->path, rel, 127);
    f->path[127] = '\0';
    f->pos = 0;
    f->data = NULL;
    f->size = 0;
    f->allocated = 0;

    switch (mt->type) {
    case VFS_INITRD: {
        size_t sz = 0;
        void* ptr = tar_get_file(rel, &sz);
        if (!ptr) return -1;
        f->data = ptr;
        f->size = (uint32_t)sz;
        f->allocated = 0;
        break;
    }
    case VFS_EXT2: {
        uint32_t ino = 0;
        ext2_inode_t fi;
        if (ext2_lookup(rel, &ino, &fi) == 0) {
            f->size = fi.i_size;
            if (f->size > 0) {
                f->data = kmalloc(f->size);
                if (!f->data) return -1;
                f->allocated = 1;
                int n = ext2_read_file(rel, (uint8_t*)f->data, f->size);
                if (n < 0) {
                    kfree(f->data);
                    f->data = NULL;
                    return -1;
                }
            }
        } else {
            /* File does not exist yet (e.g. creating a new file) */
            f->data = NULL;
            f->size = 0;
            f->allocated = 0;
        }
        break;
    }
    case VFS_FAT16:
    case VFS_FAT32:
        break;
    default:
        return -1;
    }

    f->state = VFS_FD_USED;
    return fd;
}

int vfs_read(int fd, void* buf, uint32_t len) {
    if (fd < 0 || fd >= VFS_MAX_FDS) return -1;
    vfs_fd_t* f = &open_files[fd];
    if (f->state != VFS_FD_USED) return -1;

    switch (f->fs_type) {
    case VFS_INITRD:
    case VFS_EXT2: {
        if (!f->data && f->size == 0) return 0;
        if (!f->data) return -1;
        uint32_t avail = (f->size > f->pos) ? (f->size - f->pos) : 0;
        if (len > avail) len = avail;
        memcpy(buf, (uint8_t*)f->data + f->pos, len);
        f->pos += len;
        return (int)len;
    }
    case VFS_FAT16: {
        static uint8_t fat16_tmp[65536];
        int total = fat16_read_file(f->path, fat16_tmp, sizeof(fat16_tmp));
        if (total < 0) return -1;
        if (f->pos >= (uint32_t)total) return 0;
        uint32_t avail = (uint32_t)total - f->pos;
        if (len > avail) len = avail;
        memcpy(buf, fat16_tmp + f->pos, len);
        f->pos += len;
        return (int)len;
    }
    case VFS_FAT32: {
        if (!f->data) return -1;
        uint32_t avail = (f->size > f->pos) ? (f->size - f->pos) : 0;
        if (len > avail) len = avail;
        memcpy(buf, (uint8_t*)f->data + f->pos, len);
        f->pos += len;
        return (int)len;
    }
    default:
        return -1;
    }
}

int vfs_write(int fd, const void* buf, uint32_t len) {
    if (fd < 0 || fd >= VFS_MAX_FDS) return -1;
    vfs_fd_t* f = &open_files[fd];
    if (f->state != VFS_FD_USED) return -1;

    switch (f->fs_type) {
    case VFS_EXT2: {
        int w = ext2_write_file(f->path, (const uint8_t*)buf, len);
        if (w >= 0) {
            f->size = (uint32_t)w;
            f->pos += (uint32_t)w;
        }
        return w;
    }
    case VFS_FAT16:
        return fat16_write_file(f->path, (const uint8_t*)buf, len);
    case VFS_FAT32:
        return fat32_write_file(f->path, (const uint8_t*)buf, len);
    case VFS_INITRD:
        return -1; /* Initrd is read-only */
    default:
        return -1;
    }
}

int vfs_close(int fd) {
    if (fd < 0 || fd >= VFS_MAX_FDS) return -1;
    vfs_fd_t* f = &open_files[fd];
    if (f->allocated && f->data) {
        kfree(f->data);
        f->data = NULL;
    }
    f->state = VFS_FD_FREE;
    return 0;
}

int vfs_ls(const char* path, char names[][64], int max) {
    char norm[256];
    vfs_normalize_path(path, norm, sizeof(norm));

    vfs_mount_t* mt = vfs_find_mount(norm);
    if (!mt) return -1;

    const char* rel = vfs_strip_prefix(norm, mt->mount_point);
    int count = 0;

    switch (mt->type) {
    case VFS_EXT2:
        return ext2_ls_dir(rel, names, max);

    case VFS_INITRD: {
        char name[100];
        int idx = 0;
        while (count < max && tar_get_file_at_index(idx, name)) {
            strncpy(names[count], name, 63);
            names[count][63] = '\0';
            count++;
            idx++;
        }
        return count;
    }
    case VFS_FAT16: {
        fat16_file_info_t files[64];
        int n = fat16_list_files(files, max < 64 ? max : 64);
        if (n < 0) n = 0;
        for (int i = 0; i < n && count < max; i++) {
            strncpy(names[count], files[i].name, 63);
            names[count][63] = '\0';
            count++;
        }
        return count;
    }
    case VFS_FAT32: {
        fat32_file_info_t files[64];
        int n = fat32_list_files(files, max < 64 ? max : 64);
        if (n < 0) n = 0;
        for (int i = 0; i < n && count < max; i++) {
            strncpy(names[count], files[i].name, 63);
            names[count][63] = '\0';
            count++;
        }
        return count;
    }
    default:
        return 0;
    }
}

int vfs_create_file(const char* path, const void* buf, uint32_t len) {
    char norm[256];
    vfs_normalize_path(path, norm, sizeof(norm));

    vfs_mount_t* mt = vfs_find_mount(norm);
    if (!mt) return -1;

    const char* rel = vfs_strip_prefix(norm, mt->mount_point);

    if (mt->type == VFS_EXT2) {
        return ext2_write_file(rel, (const uint8_t*)buf, len);
    } else if (mt->type == VFS_FAT16) {
        return fat16_write_file(rel, (const uint8_t*)buf, len);
    } else if (mt->type == VFS_FAT32) {
        return fat32_write_file(rel, (const uint8_t*)buf, len);
    }
    return -1;
}

int vfs_unlink(const char* path) {
    char norm[256];
    vfs_normalize_path(path, norm, sizeof(norm));

    vfs_mount_t* mt = vfs_find_mount(norm);
    if (!mt) return -1;

    const char* rel = vfs_strip_prefix(norm, mt->mount_point);

    if (mt->type == VFS_EXT2) {
        return ext2_delete_file(rel);
    }
    return -1;
}

int vfs_read_all(const char* path, uint8_t** out_buf, size_t* out_size, int* out_is_malloc) {
    if (!path || !out_buf || !out_size) return -1;
    char norm[256];
    vfs_normalize_path(path, norm, sizeof(norm));

    /* 0. Explicit /initrd request: read directly from initrd RAM disk */
    if (strncmp(norm, "/initrd", 7) == 0 && (norm[7] == '/' || norm[7] == '\0')) {
        const char* tar_path = norm + 7;
        while (*tar_path == '/') tar_path++;
        size_t sz = 0;
        void* ptr = tar_get_file(tar_path, &sz);
        if (ptr) {
            *out_buf = (uint8_t*)ptr;
            *out_size = sz;
            if (out_is_malloc) *out_is_malloc = 0;
            return 0;
        }
        return -1;
    }

    /* 1. If persistent root is active or path targets EXT2, try EXT2 first */
    if (s_is_persistent || ext2_is_mounted()) {
        const char* rel = norm;
        while (*rel == '/') rel++;
        uint32_t ino = 0;
        ext2_inode_t fi;
        if (ext2_lookup(rel, &ino, &fi) == 0 && fi.i_size > 0) {
            uint8_t* mem = (uint8_t*)kmalloc(fi.i_size + 1);
            if (mem) {
                int n = ext2_read_file(rel, mem, fi.i_size);
                if (n >= 0) {
                    mem[n] = '\0';
                    *out_buf = mem;
                    *out_size = (size_t)n;
                    if (out_is_malloc) *out_is_malloc = 1;
                    return 0;
                }
                kfree(mem);
            }
        }
    }

    /* 2. Fallback to initrd RAM disk */
    const char* tar_path = norm;
    while (*tar_path == '/') tar_path++;

    size_t sz = 0;
    void* ptr = tar_get_file(tar_path, &sz);
    if (ptr) {
        *out_buf = (uint8_t*)ptr;
        *out_size = sz;
        if (out_is_malloc) *out_is_malloc = 0;
        return 0;
    }

    return -1;
}

void vfs_free_read_all(uint8_t* buf, int is_malloc) {
    if (is_malloc && buf) {
        kfree(buf);
    }
}

void vfs_print_mounts(void) {
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK));
    terminal_writestring("\n  VFS Mount Table\n");
    terminal_setcolor(vga_entry_color(VGA_COLOR_DARK_GREY, VGA_COLOR_BLACK));
    terminal_writestring("  ──────────────────────────────────────────\n");
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));

    int found = 0;
    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (!mounts[i].active) continue;
        terminal_setcolor(vga_entry_color(VGA_COLOR_WHITE, VGA_COLOR_BLACK));
        terminal_printf("  %-20s", mounts[i].mount_point);
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK));
        terminal_printf("%-8s", vfs_type_name(mounts[i].type));
        terminal_setcolor(vga_entry_color(VGA_COLOR_DARK_GREY, VGA_COLOR_BLACK));
        terminal_printf("%s\n", (mounts[i].flags & VFS_RDONLY) ? "ro" : "rw");
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
        found++;
    }
    if (!found) terminal_writestring("  (no mounts)\n");
    terminal_putchar('\n');
}
