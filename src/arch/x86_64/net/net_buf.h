#ifndef ELSEA_X86_64_NET_BUF_H
#define ELSEA_X86_64_NET_BUF_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define NET_BUF_SIZE          2048
#define NET_BUF_POOL_CAPACITY 128

#define NET_BUF_STATE_FREE         0
#define NET_BUF_STATE_ALLOCATED    1
#define NET_BUF_STATE_DEVICE_OWNED 2
#define NET_BUF_STATE_RX_READY     3

typedef struct net_buf {
    uint8_t*  data;        /* Virtual pointer to 2048-byte buffer */
    uint64_t  phys_addr;   /* 32-bit DMA physical address */
    uint16_t  len;         /* Current packet length in bytes */
    uint16_t  capacity;    /* Total capacity (NET_BUF_SIZE) */
    uint8_t   state;       /* Current buffer ownership state */
    uint8_t   pool_index;  /* Index inside the static pool */
    uint16_t  flags;       /* Reserved metadata / protocol flags */
} net_buf_t;

int        net_buf_pool_init(void);
net_buf_t* net_buf_alloc(void);
void       net_buf_free(net_buf_t* buf);
net_buf_t* net_buf_get_by_phys(uint64_t phys);
uint32_t   net_buf_free_count(void);

static inline void net_buf_sync_to_device(net_buf_t* buf) {
    (void)buf;
    __asm__ volatile ("mfence" ::: "memory");
}

static inline void net_buf_sync_from_device(net_buf_t* buf) {
    (void)buf;
    __asm__ volatile ("mfence" ::: "memory");
}

void       net_buf_test(void);

#endif /* ELSEA_X86_64_NET_BUF_H */
