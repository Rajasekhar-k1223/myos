# ELSEA OS Sprint 6 Phase 7: User-Space Networking Library

## 1. Directory Structure & Header Exposure

The user-space networking environment is provided via two layers:
1. Standard C library headers under `libc/include/`:
   - `sys/socket.h`: Standard socket types, options, flags, and prototypes.
   - `netinet/in.h`: `struct sockaddr_in`, `in_addr_t`, `IPPROTO_*` definitions.
   - `arpa/inet.h`: Network address byte-order and presentation conversions.
2. Low-level ELFEA 64-bit runtime (`src/user64/libelsea64.h` & `libelsea64.c`).

## 2. Address Conversion Utilities

The library includes native implementations of:
- `inet_addr(const char *cp)`: Converts IPv4 dotted-decimal string into network-byte-order `uint32_t`.
- `inet_ntoa(struct in_addr in)`: Formats 32-bit IPv4 address into static dotted-decimal string buffer.
- `inet_aton(const char *cp, struct in_addr *inp)`: Validates and converts dotted-decimal string.
- `htons`, `ntohs`, `htonl`, `ntohl`: Fast inline byte-swapping functions for x86-64.

## 3. Syscall Wrapper Signatures

Direct `int 0x80` wrappers implemented in `src/user64/libelsea64.c`:
- `int sys_socket(int domain, int type, int protocol)`
- `int sys_bind(int sockfd, const struct sockaddr *addr, socklen_t addrlen)`
- `int sys_listen(int sockfd, int backlog)`
- `int sys_accept(int sockfd, struct sockaddr *addr, socklen_t *addrlen)`
- `int sys_connect(int sockfd, const struct sockaddr *addr, socklen_t addrlen)`
- `ssize_t sys_send(int sockfd, const void *buf, size_t len, int flags)`
- `ssize_t sys_recv(int sockfd, void *buf, size_t len, int flags)`
- `ssize_t sys_sendto(int sockfd, const void *buf, size_t len, int flags, const struct sockaddr *dest_addr, socklen_t addrlen)`
- `ssize_t sys_recvfrom(int sockfd, void *buf, size_t len, int flags, struct sockaddr *src_addr, socklen_t *addrlen)`
- `int sys_shutdown(int sockfd, int how)`
- `int sys_getsockname(int sockfd, struct sockaddr *addr, socklen_t *addrlen)`
- `int sys_getpeername(int sockfd, struct sockaddr *addr, socklen_t *addrlen)`
- `int sys_getsockopt(int sockfd, int level, int optname, void *optval, socklen_t *optlen)`
- `int sys_setsockopt(int sockfd, int level, int optname, const void *optval, socklen_t optlen)`
- `int sys_poll(struct pollfd *fds, nfds_t nfds, int timeout)`
