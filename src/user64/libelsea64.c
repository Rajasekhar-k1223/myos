#include "libelsea64.h"
#include <stdarg.h>

static inline int64_t syscall0(uint64_t num) {
    int64_t ret;
    __asm__ volatile ("int $0x80" : "=a"(ret) : "a"(num) : "rcx", "r11", "memory");
    return ret;
}

static inline int64_t syscall1(uint64_t num, uint64_t arg1) {
    int64_t ret;
    __asm__ volatile ("int $0x80" : "=a"(ret) : "a"(num), "D"(arg1) : "rcx", "r11", "memory");
    return ret;
}

static inline int64_t syscall2(uint64_t num, uint64_t arg1, uint64_t arg2) {
    int64_t ret;
    __asm__ volatile ("int $0x80" : "=a"(ret) : "a"(num), "D"(arg1), "S"(arg2) : "rcx", "r11", "memory");
    return ret;
}

static inline int64_t syscall3(uint64_t num, uint64_t arg1, uint64_t arg2, uint64_t arg3) {
    int64_t ret;
    __asm__ volatile ("int $0x80" : "=a"(ret) : "a"(num), "D"(arg1), "S"(arg2), "d"(arg3) : "rcx", "r11", "memory");
    return ret;
}

void sys_exit(int code) {
    syscall1(SYS_EXIT, (uint64_t)code);
    while (1) {}
}

int64_t sys_write(int fd, const void* buf, size_t count) {
    return syscall3(SYS_WRITE, (uint64_t)fd, (uint64_t)buf, (uint64_t)count);
}

int64_t sys_read(int fd, void* buf, size_t count) {
    return syscall3(SYS_READ, (uint64_t)fd, (uint64_t)buf, (uint64_t)count);
}

int sys_open(const char* path, int flags) {
    return (int)syscall2(SYS_OPEN, (uint64_t)path, (uint64_t)flags);
}

int sys_close(int fd) {
    return (int)syscall1(SYS_CLOSE, (uint64_t)fd);
}

int64_t sys_seek(int fd, int64_t offset, int whence) {
    return syscall3(SYS_SEEK, (uint64_t)fd, (uint64_t)offset, (uint64_t)whence);
}

int sys_stat(const char* path, stat_t* st) {
    return (int)syscall2(SYS_STAT, (uint64_t)path, (uint64_t)st);
}

int sys_readdir(const char* path, int index, dirent_t* dent) {
    return (int)syscall3(SYS_READDIR, (uint64_t)path, (uint64_t)index, (uint64_t)dent);
}

int sys_create(const char* path, uint32_t mode) {
    return (int)syscall2(SYS_CREATE, (uint64_t)path, (uint64_t)mode);
}

int sys_unlink(const char* path) {
    return (int)syscall1(SYS_UNLINK, (uint64_t)path);
}

int sys_mkdir(const char* path) {
    return (int)syscall1(SYS_MKDIR, (uint64_t)path);
}

uint32_t sys_getpid(void) {
    return (uint32_t)syscall0(SYS_GETPID);
}

uint32_t sys_getppid(void) {
    return (uint32_t)syscall0(SYS_GETPPID);
}

void sys_yield(void) {
    syscall0(SYS_YIELD);
}

void sys_sleep(uint32_t ms) {
    syscall1(SYS_SLEEP, (uint64_t)ms);
}

int sys_wait(int pid, int* status) {
    return (int)syscall2(SYS_WAIT, (uint64_t)pid, (uint64_t)status);
}

int sys_exec(const char* path) {
    return (int)syscall1(SYS_EXEC, (uint64_t)path);
}

uint64_t sys_uptime(void) {
    return (uint64_t)syscall0(SYS_UPTIME);
}

void sys_clear(void) {
    syscall0(SYS_CLEAR);
}

int sys_ps(proc_info_t* buf, int max_entries) {
    return (int)syscall2(SYS_PS, (uint64_t)buf, (uint64_t)max_entries);
}

int sys_gfx_info(gfx_info_t* info) {
    return (int)syscall1(SYS_GFX_INFO, (uint64_t)info);
}

int sys_gfx_present(const gfx_present_t* req) {
    return (int)syscall1(SYS_GFX_PRESENT, (uint64_t)req);
}

int sys_get_event(input_event_t* ev) {
    return (int)syscall1(SYS_GET_EVENT, (uint64_t)ev);
}

/* Helpers */
size_t strlen(const char* s) {
    size_t len = 0;
    while (s && s[len]) len++;
    return len;
}

int strcmp(const char* s1, const char* s2) {
    while (*s1 && (*s1 == *s2)) {
        s1++;
        s2++;
    }
    return *(const unsigned char*)s1 - *(const unsigned char*)s2;
}

int strncmp(const char* s1, const char* s2, size_t n) {
    while (n && *s1 && (*s1 == *s2)) {
        s1++;
        s2++;
        n--;
    }
    if (n == 0) return 0;
    return *(const unsigned char*)s1 - *(const unsigned char*)s2;
}

char* strcpy(char* dest, const char* src) {
    char* ret = dest;
    while ((*dest++ = *src++)) {}
    return ret;
}

char* strncpy(char* dest, const char* src, size_t n) {
    char* ret = dest;
    while (n && (*dest++ = *src++)) n--;
    while (n--) *dest++ = '\0';
    return ret;
}

char* strcat(char* dest, const char* src) {
    char* ret = dest;
    while (*dest) dest++;
    while ((*dest++ = *src++)) {}
    return ret;
}

char* strchr(const char* s, int c) {
    while (*s) {
        if (*s == (char)c) return (char*)s;
        s++;
    }
    return (c == 0) ? (char*)s : 0;
}

char* strrchr(const char* s, int c) {
    const char* last = NULL;
    while (*s) {
        if (*s == (char)c) last = s;
        s++;
    }
    if (c == 0) return (char*)s;
    return (char*)last;
}

void* memset(void* dest, int val, size_t len) {
    uint8_t* d = (uint8_t*)dest;
    uint8_t byte_val = (uint8_t)val;

    while (len && ((uintptr_t)d & 7)) {
        *d++ = byte_val;
        len--;
    }

    if (len >= 8) {
        uint64_t qword_val = (uint64_t)byte_val;
        qword_val |= (qword_val << 8);
        qword_val |= (qword_val << 16);
        qword_val |= (qword_val << 32);

        uint64_t* qd = (uint64_t*)d;
        size_t qwords = len / 8;
        while (qwords--) {
            *qd++ = qword_val;
        }
        d = (uint8_t*)qd;
        len %= 8;
    }

    while (len--) {
        *d++ = byte_val;
    }
    return dest;
}

void* memcpy(void* dest, const void* src, size_t len) {
    uint8_t* d = (uint8_t*)dest;
    const uint8_t* s = (const uint8_t*)src;

    if (len >= 8) {
        size_t qwords = len / 8;
        uint64_t* qd = (uint64_t*)d;
        const uint64_t* qs = (const uint64_t*)s;
        while (qwords--) {
            *qd++ = *qs++;
        }
        d = (uint8_t*)qd;
        s = (const uint8_t*)qs;
        len %= 8;
    }

    while (len--) {
        *d++ = *s++;
    }
    return dest;
}

void* memmove(void* dest, const void* src, size_t len) {
    uint8_t* d = (uint8_t*)dest;
    const uint8_t* s = (const uint8_t*)src;
    if (d < s) {
        while (len--) *d++ = *s++;
    } else {
        d += len;
        s += len;
        while (len--) *--d = *--s;
    }
    return dest;
}

int memcmp(const void* s1, const void* s2, size_t n) {
    const uint8_t* p1 = (const uint8_t*)s1;
    const uint8_t* p2 = (const uint8_t*)s2;
    while (n--) {
        if (*p1 != *p2) return *p1 - *p2;
        p1++;
        p2++;
    }
    return 0;
}

void print(const char* str) {
    if (!str) return;
    sys_write(1, str, strlen(str));
}

void println(const char* str) {
    print(str);
    print("\n");
}

static void print_number(int64_t num, int base) {
    char buf[32];
    int i = 0;
    bool neg = false;
    if (num < 0 && base == 10) {
        neg = true;
        num = -num;
    }
    uint64_t n = (uint64_t)num;
    if (n == 0) {
        buf[i++] = '0';
    } else {
        while (n > 0) {
            int rem = n % base;
            buf[i++] = (rem < 10) ? ('0' + rem) : ('a' + rem - 10);
            n /= base;
        }
    }
    if (neg) buf[i++] = '-';
    char rev[32];
    for (int j = 0; j < i; j++) rev[j] = buf[i - 1 - j];
    rev[i] = '\0';
    print(rev);
}

void printf(const char* format, ...) {
    va_list args;
    va_start(args, format);

    while (*format) {
        if (*format == '%') {
            format++;
            bool left_align = false;
            int width = 0;

            if (*format == '-') {
                left_align = true;
                format++;
            }

            while (*format >= '0' && *format <= '9') {
                width = width * 10 + (*format - '0');
                format++;
            }

            if (*format == 's') {
                const char* s = va_arg(args, const char*);
                const char* str = s ? s : "(null)";
                int len = (int)strlen(str);
                if (left_align) {
                    print(str);
                    for (int p = len; p < width; p++) print(" ");
                } else {
                    for (int p = len; p < width; p++) print(" ");
                    print(str);
                }
            } else if (*format == 'd' || *format == 'i') {
                int d = va_arg(args, int);
                print_number(d, 10);
            } else if (*format == 'u') {
                uint32_t u = va_arg(args, uint32_t);
                print_number(u, 10);
            } else if (*format == 'x') {
                uint64_t x = va_arg(args, uint64_t);
                print("0x");
                print_number(x, 16);
            } else if (*format == 'c') {
                char c = (char)va_arg(args, int);
                char cb[2] = {c, '\0'};
                print(cb);
            } else if (*format == '%') {
                print("%");
            }
        } else {
            char cb[2] = {*format, '\0'};
            print(cb);
        }
        format++;
    }

    va_end(args);
}
