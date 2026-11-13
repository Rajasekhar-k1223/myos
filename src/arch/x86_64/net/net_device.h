#ifndef ELSEA_X86_64_NET_DEVICE_H
#define ELSEA_X86_64_NET_DEVICE_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define NET_DEVICE_MAX 4
#define NET_NAME_MAX   16

struct net_device;

typedef void (*net_rx_handler_t)(struct net_device* dev, const uint8_t* frame, size_t len);

typedef struct net_device_ops {
    int  (*init)(struct net_device* dev);
    int  (*shutdown)(struct net_device* dev);
    int  (*transmit)(struct net_device* dev, const void* frame, size_t len);
    int  (*poll_rx)(struct net_device* dev);
    void (*handle_irq)(struct net_device* dev);
} net_device_ops_t;

typedef struct net_device {
    char             name[NET_NAME_MAX];
    uint8_t          mac_addr[6];
    bool             link_up;
    uint16_t         mtu;

    /* PCI Identity */
    uint16_t         pci_segment;
    uint8_t          pci_bus;
    uint8_t          pci_slot;
    uint8_t          pci_func;
    uint16_t         pci_vendor_id;
    uint16_t         pci_device_id;

    /* MMIO Configuration */
    uint64_t         mmio_phys;
    uint64_t         mmio_virt;
    uint64_t         mmio_size;

    /* Operations & Callbacks */
    net_device_ops_t ops;
    net_rx_handler_t rx_handler;

    /* Packet & Error Counters */
    uint64_t         tx_packets;
    uint64_t         tx_bytes;
    uint64_t         tx_errors;
    uint64_t         tx_dropped;
    uint64_t         rx_packets;
    uint64_t         rx_bytes;
    uint64_t         rx_errors;
    uint64_t         rx_dropped;

    /* Driver Private Context */
    void*            priv;

    /* Extended Hardware & Driver Info (Phase 8) */
    char             driver_name[32];
    uint32_t         speed_mbps;
    bool             full_duplex;
} net_device_t;

int           net_device_register(net_device_t* dev);
int           net_device_unregister(net_device_t* dev);
net_device_t* net_device_get_default(void);
net_device_t* net_device_get_by_name(const char* name);
uint32_t      net_device_count(void);
int           net_device_set_rx_handler(net_device_t* dev, net_rx_handler_t handler);
void          net_device_test(void);

#endif /* ELSEA_X86_64_NET_DEVICE_H */

