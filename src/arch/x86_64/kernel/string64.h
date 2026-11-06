#ifndef ELSEA_STRING64_H
#define ELSEA_STRING64_H

#include <stdint.h>
#include <stddef.h>

void*  memset(void* dest, int val, size_t len);
void*  memcpy(void* dest, const void* src, size_t len);
void*  memmove(void* dest, const void* src, size_t len);
int    memcmp(const void* s1, const void* s2, size_t n);

size_t strlen(const char* s);
int    strcmp(const char* s1, const char* s2);
int    strncmp(const char* s1, const char* s2, size_t n);
char*  strcpy(char* dest, const char* src);
char*  strncpy(char* dest, const char* src, size_t n);
char*  strcat(char* dest, const char* src);
char*  strncat(char* dest, const char* src, size_t n);

#endif /* ELSEA_STRING64_H */

