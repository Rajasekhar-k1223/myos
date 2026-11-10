# ELSEA OS — Sprint 6 Phase 1: Report 03
# Network Device Abstraction Layer (`net_device_t`)

## 1. Executive Summary

To avoid coupling the network stack directly to hardware-specific controller logic, Sprint 6 Phase 1 establishes the first modular network device abstraction in ELSEA OS.

The abstraction decouples higher-level networking layers (ARP, IPv4, DHCP, sockets) from physical or virtual Ethernet drivers (e.g. Intel e1000, Realtek RTL8139, VirtIO-Net, or future Wi-Fi drivers).

---

## 2. Architecture & Interfaces

The network device interface is defined in:
- Header: `src/arch/x86_64/net/net_device.h`
- Implementation: `src/arch/x86_64/net/net_device.c`

### 2.1 Interface Definition (`net_device_ops_t`)

```c
typedef struct net_device net_device_t;

typedef struct {
    int (*init)(net_device_t *dev);
    int (*start)(net_device_t *dev);
    int (*stop)(net_device_t *dev);
    int (*transmit)(net_device_t *dev, net_buf_t *buf);
    int (*poll_rx)(net_device_t *dev);
    int (*get_stats)(net_device_t *dev, void *stats_out);
} net_device_ops_t;
```

### 2.2 Network Device Structure

```c
struct net_device {
    char name[16];                  /* e.g., "eth0" */
    uint8_t mac_addr[6];            /* Hardware MAC address */
    uint32_t flags;                 /* NET_DEV_FLAG_UP, RUNNING, LINK_UP */
    uint32_t mtu;                   /* Maximum Transmission Unit (default 1500) */
    
    net_device_ops_t ops;           /* Hardware function pointers */
    void *priv;                     /* Driver-private context */
    
    /* Statistics */
    uint64_t rx_packets;
    uint64_t tx_packets;
    uint64_t rx_bytes;
    uint64_t tx_bytes;
    uint64_t rx_errors;
    uint64_t tx_errors;
    uint64_t rx_dropped;
    uint64_t tx_dropped;
    
    /* Packet reception callback */
    net_rx_handler_t rx_handler;
    void *rx_context;
    
    spinlock64_t lock;
};
```

---

## 3. Global Device Registry

The kernel maintains a global device registry supporting up to 8 concurrent network interfaces (`MAX_NET_DEVICES = 8`):

- **`net_device_register(net_device_t *dev)`**: Registers a device, assigns the default network device if none exists, and marks it available to the system.
- **`net_device_unregister(net_device_t *dev)`**: Removes the device from the registry under lock.
- **`net_device_get_by_name(const char *name)`**: Finds a device pointer by name (e.g. `"eth0"`).
- **`net_device_get_default(void)`**: Returns the primary interface (e.g. for packet transmission).
- **`net_device_count(void)`**: Returns the number of active interfaces.

---

## 4. Packet Ingress / Egress Abstraction

### 4.1 Transmission (`net_device_transmit`)
Higher layers construct a packet in a `net_buf_t` and call:
```c
int net_device_transmit(net_device_t *dev, net_buf_t *buf);
```
The device wrapper validates buffer pointers, checks `NET_DEV_FLAG_UP` and `NET_DEV_FLAG_LINK_UP`, invokes `dev->ops.transmit()`, and atomically updates `tx_packets` and `tx_bytes`.

### 4.2 Ingress Handlers (`net_device_receive`)
Drivers invoke `net_device_receive(dev, buf)` upon receiving an Ethernet frame from hardware:
- Validates frame minimum (14 bytes) and maximum (1518 bytes) length.
- Increments `rx_packets` and `rx_bytes`.
- Dispatches the buffer to `dev->rx_handler` (to be connected to ARP/IP packet decoders in Phase 2).
- Automatically recycles or frees buffers if no handler is registered.

---

## 5. Verification & Test Evidence

Validated through `net_device_test()` during boot:

| Test ID | Objective | Expected | Result |
| :--- | :--- | :--- | :--- |
| **TEST-NET-12** | Registration Interface | Device registered into global table | **PASS** |
| **TEST-NET-13** | Device Name Lookup | Lookup for `"test0"` returns device pointer | **PASS** |
| **TEST-NET-14** | Transmit & Counter Tracking | `tx_packets` increments to 1, `tx_bytes` to 64 | **PASS** |

### Console Verification Evidence:
```text
[NET_DEV] Initialized network device subsystem
[NET_DEV] Running net_device validation test...
[NET_DEV] Test 1: Device registration: OK
[NET_DEV] Test 2: Device lookup: OK
[NET_DEV] Test 3: Transmit & stats: OK
[NET_DEV] Test passed.
```
