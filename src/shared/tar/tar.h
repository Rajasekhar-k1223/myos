#ifndef ELSEA_SHARED_TAR_H
#define ELSEA_SHARED_TAR_H

#include "shared/types64.h"

#define TAR_MAGIC "ustar"

typedef struct {
    char name[100];
    char mode[8];
    char uid[8];
    char gid[8];
    char size[12];
    char mtime[12];
    char chksum[8];
    char typeflag;
    char linkname[100];
    char magic[6];
    char version[2];
    char uname[32];
    char gname[32];
    char devmajor[8];
    char devminor[8];
    char prefix[155];
    char pad[12];
} __attribute__((packed)) tar_header_t;

bool   tar64_init(uint64_t phys_base, uint64_t size_bytes);
bool   tar64_is_valid(void);
uint64_t tar64_get_base_address(void);
size_t tar64_get_archive_size(void);

bool   tar64_lookup(const char* path, const void** out_ptr, size_t* out_size, bool* out_is_dir);
int    tar64_read(const char* path, void* buf, size_t offset, size_t count);
int    tar64_readdir(const char* dir_path, char names[][64], int max_entries);

#endif /* ELSEA_SHARED_TAR_H */

