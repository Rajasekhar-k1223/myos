#include "vfs.h"
#include "shared/tar/tar.h"
#include "shared/ext2/ext2.h"
#include "arch/x86_64/memory/heap64.h"
#include "arch/x86_64/kernel/string64.h"
#include "arch/x86_64/drivers/serial64.h"

static vfs_mount_t s_mounts[VFS_MAX_MOUNTS];
static vfs_file_t  s_files[VFS_MAX_FDS];

void vfs64_init(void) {
    memset(s_mounts, 0, sizeof(s_mounts));
    memset(s_files, 0, sizeof(s_files));
    serial64_print("[VFS-64] Initialized 64-bit Virtual Filesystem.\n");
}

int vfs64_mount(const char* point, vfs_type_t type, uint32_t flags) {
    if (!point) return -1;

    /* Check if already mounted */
    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (s_mounts[i].is_active && strcmp(s_mounts[i].mount_point, point) == 0) {
            s_mounts[i].type = type;
            s_mounts[i].flags = flags;
            return i;
        }
    }

    /* Find free slot */
    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (!s_mounts[i].is_active) {
            strncpy(s_mounts[i].mount_point, point, 31);
            s_mounts[i].type = type;
            s_mounts[i].is_active = true;
            s_mounts[i].flags = flags;

            serial64_print("[VFS-64] Mounted ");
            serial64_print(point);
            serial64_print(type == VFS_TYPE_TAR ? " (TAR initrd)" : (type == VFS_TYPE_EXT2 ? " (EXT2)" : ""));
            serial64_print("\n");
            return i;
        }
    }

    return -1;
}

int vfs64_unmount(const char* point) {
    if (!point) return -1;
    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (s_mounts[i].is_active && strcmp(s_mounts[i].mount_point, point) == 0) {
            s_mounts[i].is_active = false;
            serial64_print("[VFS-64] Unmounted ");
            serial64_print(point);
            serial64_print("\n");
            return 0;
        }
    }
    return -1;
}

static void normalize_path(const char* in, char* out, size_t out_max) {
    if (!in || !out || out_max < 2) return;

    size_t o = 0;
    out[o++] = '/';

    while (*in == '/') in++;

    while (*in && o < out_max - 1) {
        if (*in == '/') {
            while (*in == '/') in++;
            if (*in && o < out_max - 1) out[o++] = '/';
        } else {
            out[o++] = *in++;
        }
    }
    out[o] = '\0';
}

static int find_mount_for_path(const char* norm_path, const char** out_subpath) {
    int best_match = -1;
    size_t best_len = 0;

    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (!s_mounts[i].is_active) continue;

        const char* mp = s_mounts[i].mount_point;
        size_t mp_len = strlen(mp);

        if (strcmp(mp, "/") == 0) {
            if (best_len == 0) {
                best_match = i;
                best_len = 1;
            }
        } else {
            if (strncmp(norm_path, mp, mp_len) == 0) {
                if (norm_path[mp_len] == '\0' || norm_path[mp_len] == '/') {
                    if (mp_len > best_len) {
                        best_match = i;
                        best_len = mp_len;
                    }
                }
            }
        }
    }

    if (best_match >= 0 && out_subpath) {
        const char* mp = s_mounts[best_match].mount_point;
        size_t mp_len = strlen(mp);
        if (strcmp(mp, "/") == 0) {
            *out_subpath = norm_path;
        } else {
            const char* sub = norm_path + mp_len;
            if (*sub == '\0') *out_subpath = "/";
            else *out_subpath = sub;
        }
    }

    return best_match;
}

int vfs64_switch_root(const char* new_root_point) {
    int new_mount_idx = -1;
    int old_root_idx  = -1;

    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (s_mounts[i].is_active) {
            if (strcmp(s_mounts[i].mount_point, new_root_point) == 0) {
                new_mount_idx = i;
            } else if (strcmp(s_mounts[i].mount_point, "/") == 0) {
                old_root_idx = i;
            }
        }
    }

    if (new_mount_idx < 0) return -1;

    /* Move old root to /initrd for emergency recovery if old root was TAR */
    if (old_root_idx >= 0) {
        strncpy(s_mounts[old_root_idx].mount_point, "/initrd", 31);
        serial64_print("[VFS-64] Preserving initial RAM disk at /initrd\n");
    }

    /* Move new mount point to / */
    strncpy(s_mounts[new_mount_idx].mount_point, "/", 31);
    serial64_print("[VFS-64] Persistent root active: / -> EXT2 (read-write)\n");

    return 0;
}

bool vfs64_is_persistent_root(void) {
    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (s_mounts[i].is_active && strcmp(s_mounts[i].mount_point, "/") == 0) {
            return (s_mounts[i].type == VFS_TYPE_EXT2);
        }
    }
    return false;
}

void vfs64_print_mounts(void) {
    serial64_print("[VFS-64] Active mounts:\n");
    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (s_mounts[i].is_active) {
            serial64_print("  ");
            serial64_print(s_mounts[i].mount_point);
            serial64_print(" -> ");
            serial64_print(s_mounts[i].type == VFS_TYPE_TAR ? "initrd.tar" : (s_mounts[i].type == VFS_TYPE_EXT2 ? "EXT2" : "none"));
            serial64_print("\n");
        }
    }
}

int vfs64_open(const char* path, int flags) {
    if (!path) return -1;

    char norm[128];
    normalize_path(path, norm, sizeof(norm));

    const char* subpath = NULL;
    int midx = find_mount_for_path(norm, &subpath);
    if (midx < 0) return -1;

    /* Find free file descriptor */
    int fd = -1;
    for (int i = 0; i < VFS_MAX_FDS; i++) {
        if (!s_files[i].is_open) { fd = i; break; }
    }
    if (fd < 0) return -1;

    s_files[fd].is_open = true;
    s_files[fd].mount_idx = midx;
    s_files[fd].flags = flags;
    s_files[fd].offset = 0;
    strncpy(s_files[fd].path, subpath, sizeof(s_files[fd].path) - 1);

    if (s_mounts[midx].type == VFS_TYPE_TAR) {
        const void* ptr = NULL;
        size_t sz = 0;
        bool is_dir = false;
        if (!tar64_lookup(subpath, &ptr, &sz, &is_dir)) {
            s_files[fd].is_open = false;
            return -1;
        }
        s_files[fd].size = sz;
    } else if (s_mounts[midx].type == VFS_TYPE_EXT2) {
        size_t sz = 0;
        bool is_dir = false;
        if (ext2_64_stat(subpath, &sz, &is_dir) != 0) {
            if (!(flags & VFS_CREAT)) {
                s_files[fd].is_open = false;
                return -1;
            }
            /* Create new file if requested */
            ext2_64_create_file(subpath, NULL, 0);
            sz = 0;
        }
        s_files[fd].size = sz;
    }

    return fd;
}

int vfs64_read(int fd, void* buf, size_t len) {
    if (fd < 0 || fd >= VFS_MAX_FDS || !s_files[fd].is_open || !buf) return -1;

    int midx = s_files[fd].mount_idx;
    if (s_mounts[midx].type == VFS_TYPE_TAR) {
        int r = tar64_read(s_files[fd].path, buf, s_files[fd].offset, len);
        if (r > 0) s_files[fd].offset += r;
        return r;
    } else if (s_mounts[midx].type == VFS_TYPE_EXT2) {
        int r = ext2_64_read_file(s_files[fd].path, buf, s_files[fd].offset, len);
        if (r > 0) s_files[fd].offset += r;
        return r;
    }
    return -1;
}

int vfs64_write(int fd, const void* buf, size_t len) {
    if (fd < 0 || fd >= VFS_MAX_FDS || !s_files[fd].is_open || !buf) return -1;

    int midx = s_files[fd].mount_idx;
    if (s_mounts[midx].type == VFS_TYPE_TAR) {
        return -1; /* TAR is read-only */
    } else if (s_mounts[midx].type == VFS_TYPE_EXT2) {
        int w = ext2_64_write_file(s_files[fd].path, buf, s_files[fd].offset, len);
        if (w > 0) s_files[fd].offset += w;
        return w;
    }
    return -1;
}

int vfs64_close(int fd) {
    if (fd < 0 || fd >= VFS_MAX_FDS || !s_files[fd].is_open) return -1;
    s_files[fd].is_open = false;
    return 0;
}

int vfs64_create_file(const char* path, const void* buf, size_t len) {
    if (!path) return -1;
    char norm[128];
    normalize_path(path, norm, sizeof(norm));

    const char* subpath = NULL;
    int midx = find_mount_for_path(norm, &subpath);
    if (midx < 0) return -1;

    if (s_mounts[midx].type == VFS_TYPE_EXT2) {
        return ext2_64_create_file(subpath, buf, len);
    }
    return -1; /* Read-only mount */
}

int vfs64_unlink(const char* path) {
    if (!path) return -1;
    char norm[128];
    normalize_path(path, norm, sizeof(norm));

    const char* subpath = NULL;
    int midx = find_mount_for_path(norm, &subpath);
    if (midx < 0) return -1;

    if (s_mounts[midx].type == VFS_TYPE_EXT2) {
        return ext2_64_unlink(subpath);
    }
    return -1;
}

int vfs64_mkdir(const char* path) {
    if (!path) return -1;
    char norm[128];
    normalize_path(path, norm, sizeof(norm));

    const char* subpath = NULL;
    int midx = find_mount_for_path(norm, &subpath);
    if (midx < 0) return -1;

    if (s_mounts[midx].type == VFS_TYPE_EXT2) {
        return ext2_64_mkdir(subpath);
    }
    return -1;
}

int vfs64_readdir(const char* path, char names[][64], int max_entries) {
    if (!path || max_entries <= 0) return -1;
    char norm[128];
    normalize_path(path, norm, sizeof(norm));

    const char* subpath = NULL;
    int midx = find_mount_for_path(norm, &subpath);
    if (midx < 0) return -1;

    if (s_mounts[midx].type == VFS_TYPE_TAR) {
        return tar64_readdir(subpath, names, max_entries);
    } else if (s_mounts[midx].type == VFS_TYPE_EXT2) {
        return ext2_64_readdir(subpath, names, max_entries);
    }
    return -1;
}

int vfs64_read_all(const char* path, uint8_t** out_buf, size_t* out_size) {
    if (!path || !out_buf || !out_size) return -1;

    int fd = vfs64_open(path, VFS_RDONLY);
    if (fd < 0) return -1;

    size_t sz = s_files[fd].size;
    uint8_t* buf = (uint8_t*)kmalloc64(sz + 1);
    if (!buf) {
        vfs64_close(fd);
        return -1;
    }

    int bytes = vfs64_read(fd, buf, sz);
    vfs64_close(fd);

    if (bytes < 0) {
        kfree64(buf);
        return -1;
    }

    buf[bytes] = '\0';
    *out_buf = buf;
    *out_size = (size_t)bytes;
    return 0;
}

void vfs64_free_read_all(uint8_t* buf) {
    if (buf) kfree64(buf);
}
