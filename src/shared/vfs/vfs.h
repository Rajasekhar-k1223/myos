#ifndef ELSEA_SHARED_VFS_H
#define ELSEA_SHARED_VFS_H

#include "shared/types64.h"

#define VFS_MAX_MOUNTS 8
#define VFS_MAX_FDS    32
#define VFS_RDONLY     1
#define VFS_RDWR       2
#define VFS_CREAT      4

typedef enum {
    VFS_TYPE_NONE = 0,
    VFS_TYPE_TAR  = 1,
    VFS_TYPE_EXT2 = 2
} vfs_type_t;

typedef struct {
    char       mount_point[32]; /* e.g. "/", "/initrd", "/mnt/ext2" */
    vfs_type_t type;
    bool       is_active;
    uint32_t   flags;
} vfs_mount_t;

typedef struct {
    bool     is_open;
    int      mount_idx;
    uint32_t flags;
    size_t   offset;
    size_t   size;
    char     path[128];
} vfs_file_t;

void vfs64_init(void);
int  vfs64_mount(const char* point, vfs_type_t type, uint32_t flags);
int  vfs64_unmount(const char* point);
int  vfs64_switch_root(const char* new_root_point);
bool vfs64_is_persistent_root(void);
void vfs64_print_mounts(void);

int  vfs64_open(const char* path, int flags);
int  vfs64_read(int fd, void* buf, size_t len);
int  vfs64_write(int fd, const void* buf, size_t len);
int  vfs64_close(int fd);

int  vfs64_create_file(const char* path, const void* buf, size_t len);
int  vfs64_unlink(const char* path);
int  vfs64_mkdir(const char* path);
int  vfs64_readdir(const char* path, char names[][64], int max_entries);
int  vfs64_read_all(const char* path, uint8_t** out_buf, size_t* out_size);
void vfs64_free_read_all(uint8_t* buf);

#endif /* ELSEA_SHARED_VFS_H */

