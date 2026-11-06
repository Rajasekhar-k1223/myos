#ifndef TAR_H
#define TAR_H

#include <stdint.h>
#include <stddef.h>

void tar_init(uint32_t address);
uint32_t tar_get_base_address(void);
size_t tar_get_archive_size(void);
void tar_ls(void);
void tar_cat(const char* filename);
void* tar_get_file(const char* filename, size_t* out_size);
int tar_get_file_at_index(int index, char* out_name);

#endif
