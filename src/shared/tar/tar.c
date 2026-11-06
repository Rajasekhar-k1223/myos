#include "tar.h"
#include "arch/x86_64/kernel/string64.h"
#include "arch/x86_64/drivers/serial64.h"

static uint64_t s_tar_base = 0;
static uint64_t s_tar_size = 0;
static bool     s_tar_valid = false;

static uint64_t parse_octal(const char* str, size_t max_len) {
    uint64_t val = 0;
    for (size_t i = 0; i < max_len && str[i]; i++) {
        if (str[i] >= '0' && str[i] <= '7') {
            val = (val << 3) | (str[i] - '0');
        } else if (str[i] == ' ' || str[i] == '\0') {
            break;
        }
    }
    return val;
}

static bool verify_header_checksum(const tar_header_t* hdr) {
    const uint8_t* bytes = (const uint8_t*)hdr;
    uint32_t unsigned_sum = 0;

    for (size_t i = 0; i < 512; i++) {
        if (i >= 148 && i < 156) {
            unsigned_sum += ' '; /* Treat chksum field as ASCII spaces */
        } else {
            unsigned_sum += bytes[i];
        }
    }

    uint64_t expected = parse_octal(hdr->chksum, 8);
    return (unsigned_sum == (uint32_t)expected);
}

bool tar64_init(uint64_t phys_base, uint64_t size_bytes) {
    s_tar_base = phys_base;
    s_tar_size = size_bytes;
    s_tar_valid = false;

    if (!phys_base || size_bytes < 512) {
        serial64_print("[TAR64] Invalid initrd parameters (base=0 or size < 512)\n");
        return false;
    }

    const tar_header_t* hdr = (const tar_header_t*)phys_base;
    if (hdr->name[0] == '\0') {
        serial64_print("[TAR64] Empty archive header!\n");
        return false;
    }

    if (!verify_header_checksum(hdr)) {
        serial64_print("[TAR64] Checksum verification failed on first header!\n");
        return false;
    }

    s_tar_valid = true;
    serial64_print("[TAR64] Valid USTAR archive confirmed at 0x");
    serial64_print_hex(phys_base);
    serial64_print(" (");
    serial64_print_dec(size_bytes);
    serial64_print(" bytes)\n");
    return true;
}

bool tar64_is_valid(void) {
    return s_tar_valid;
}

uint64_t tar64_get_base_address(void) {
    return s_tar_base;
}

size_t tar64_get_archive_size(void) {
    return (size_t)s_tar_size;
}

/* Helper to compare normalized paths */
static bool match_tar_path(const char* tar_name, const char* lookup_path) {
    /* Strip leading ./ or / from both */
    while (*tar_name == '.' || *tar_name == '/') tar_name++;
    while (*lookup_path == '.' || *lookup_path == '/') lookup_path++;

    /* Compare */
    size_t len_look = strlen(lookup_path);
    if (strncmp(tar_name, lookup_path, len_look) == 0) {
        char next = tar_name[len_look];
        if (next == '\0' || next == '/') return true;
    }
    return false;
}

bool tar64_lookup(const char* path, const void** out_ptr, size_t* out_size, bool* out_is_dir) {
    if (!s_tar_valid || !path) return false;

    /* Handle root query */
    if (strcmp(path, "/") == 0 || strcmp(path, "") == 0) {
        if (out_ptr) *out_ptr = (const void*)s_tar_base;
        if (out_size) *out_size = 0;
        if (out_is_dir) *out_is_dir = true;
        return true;
    }

    uint64_t curr = s_tar_base;
    uint64_t end  = s_tar_base + s_tar_size;

    while (curr + 512 <= end) {
        const tar_header_t* hdr = (const tar_header_t*)curr;
        if (hdr->name[0] == '\0') break; /* End of archive blocks */

        uint64_t file_size = parse_octal(hdr->size, 12);
        uint64_t data_ptr  = curr + 512;
        uint64_t next_blk  = data_ptr + ((file_size + 511) & ~511ULL);

        if (next_blk > end) {
            serial64_print("[TAR64] Truncated archive block detected!\n");
            return false;
        }

        if (match_tar_path(hdr->name, path)) {
            bool is_dir = (hdr->typeflag == '5' || hdr->name[strlen(hdr->name) - 1] == '/');
            if (out_ptr) *out_ptr = (const void*)data_ptr;
            if (out_size) *out_size = (size_t)file_size;
            if (out_is_dir) *out_is_dir = is_dir;
            return true;
        }

        curr = next_blk;
    }

    return false;
}

int tar64_read(const char* path, void* buf, size_t offset, size_t count) {
    const void* data_ptr = NULL;
    size_t file_size = 0;
    bool is_dir = false;

    if (!tar64_lookup(path, &data_ptr, &file_size, &is_dir)) return -1;
    if (is_dir) return -2;

    if (offset >= file_size) return 0;
    if (offset + count > file_size) {
        count = file_size - offset;
    }

    memcpy(buf, (const uint8_t*)data_ptr + offset, count);
    return (int)count;
}

int tar64_readdir(const char* dir_path, char names[][64], int max_entries) {
    if (!s_tar_valid || !dir_path || max_entries <= 0) return -1;

    /* Normalize target dir */
    const char* norm_dir = dir_path;
    while (*norm_dir == '.' || *norm_dir == '/') norm_dir++;
    size_t norm_dir_len = strlen(norm_dir);

    int count = 0;
    uint64_t curr = s_tar_base;
    uint64_t end  = s_tar_base + s_tar_size;

    while (curr + 512 <= end && count < max_entries) {
        const tar_header_t* hdr = (const tar_header_t*)curr;
        if (hdr->name[0] == '\0') break;

        uint64_t file_size = parse_octal(hdr->size, 12);
        uint64_t next_blk  = curr + 512 + ((file_size + 511) & ~511ULL);

        const char* name = hdr->name;
        while (*name == '.' || *name == '/') name++;

        if (norm_dir_len == 0 || (strncmp(name, norm_dir, norm_dir_len) == 0 && name[norm_dir_len] == '/')) {
            const char* subname = (norm_dir_len == 0) ? name : (name + norm_dir_len + 1);
            if (*subname) {
                /* Copy first component */
                size_t c = 0;
                while (subname[c] && subname[c] != '/' && c < 63) {
                    names[count][c] = subname[c];
                    c++;
                }
                names[count][c] = '\0';

                /* Check for duplicates */
                bool dup = false;
                for (int d = 0; d < count; d++) {
                    if (strcmp(names[d], names[count]) == 0) { dup = true; break; }
                }
                if (!dup && c > 0) count++;
            }
        }

        curr = next_blk;
    }

    return count;
}

