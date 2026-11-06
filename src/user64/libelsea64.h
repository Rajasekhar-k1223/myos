#ifndef ELSEA_USER64_LIBELSEA64_H
#define ELSEA_USER64_LIBELSEA64_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define SYS_EXIT      1
#define SYS_WRITE     2
#define SYS_READ      3
#define SYS_OPEN      4
#define SYS_CLOSE     5
#define SYS_SEEK      6
#define SYS_STAT      7
#define SYS_READDIR   8
#define SYS_CREATE    9
#define SYS_UNLINK    10
#define SYS_MKDIR     11
#define SYS_GETPID    12
#define SYS_GETPPID   13
#define SYS_YIELD     14
#define SYS_SLEEP     15
#define SYS_WAIT      16
#define SYS_EXEC      17
#define SYS_UPTIME    18
#define SYS_CLEAR     19
#define SYS_PS        20
#define SYS_GFX_INFO  21
#define SYS_GFX_PRESENT 22
#define SYS_GET_EVENT 23

typedef struct {
    uint32_t width;
    uint32_t height;
    uint32_t pitch;
    uint32_t bpp;
    uint32_t format; /* 0 = ARGB8888 */
} gfx_info_t;

typedef struct {
    uint32_t x;
    uint32_t y;
    uint32_t width;
    uint32_t height;
    uint32_t pitch;
    const void* buffer;
} gfx_present_t;

#define EVENT_TYPE_KEY_DOWN      1
#define EVENT_TYPE_KEY_UP        2
#define EVENT_TYPE_MOUSE_MOVE    3
#define EVENT_TYPE_MOUSE_BUTTON  4

typedef struct {
    uint32_t type;
    uint32_t code;
    int32_t  param1;
    int32_t  param2;
} input_event_t;

typedef struct {
    uint32_t size;
    uint32_t flags;
    uint32_t inode;
} stat_t;

typedef struct {
    char name[128];
    uint32_t size;
    uint32_t type; /* 1=file, 2=dir */
} dirent_t;

typedef struct {
    uint32_t pid;
    uint32_t ppid;
    uint32_t state;
    uint32_t cpu_ticks;
    char name[32];
} proc_info_t;

/* Syscall wrappers */
void sys_exit(int code);
int64_t sys_write(int fd, const void* buf, size_t count);
int64_t sys_read(int fd, void* buf, size_t count);
int sys_open(const char* path, int flags);
int sys_close(int fd);
int64_t sys_seek(int fd, int64_t offset, int whence);
int sys_stat(const char* path, stat_t* st);
int sys_readdir(const char* path, int index, dirent_t* dent);
int sys_create(const char* path, uint32_t mode);
int sys_unlink(const char* path);
int sys_mkdir(const char* path);
uint32_t sys_getpid(void);
uint32_t sys_getppid(void);
void sys_yield(void);
void sys_sleep(uint32_t ms);
int sys_wait(int pid, int* status);
int sys_exec(const char* path);
uint64_t sys_uptime(void);
void sys_clear(void);
int sys_ps(proc_info_t* buf, int max_entries);
int sys_gfx_info(gfx_info_t* info);
int sys_gfx_present(const gfx_present_t* req);
int sys_get_event(input_event_t* ev);

/* Userspace libc helpers */
void print(const char* str);
void println(const char* str);
void printf(const char* format, ...);
size_t strlen(const char* s);
int strcmp(const char* s1, const char* s2);
int strncmp(const char* s1, const char* s2, size_t n);
char* strcpy(char* dest, const char* src);
char* strncpy(char* dest, const char* src, size_t n);
char* strcat(char* dest, const char* src);
char* strchr(const char* s, int c);
char* strrchr(const char* s, int c);
void* memset(void* dest, int val, size_t len);
void* memcpy(void* dest, const void* src, size_t len);
void* memmove(void* dest, const void* src, size_t len);
int memcmp(const void* s1, const void* s2, size_t n);

#endif /* ELSEA_USER64_LIBELSEA64_H */

