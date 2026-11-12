#include "net_device.h"
#include "../cpu/spinlock64.h"
#include "../drivers/serial64.h"
#include <string.h>

static net_device_t* s_devices[NET_DEVICE_MAX];
static uint32_t      s_device_count = 0;
static spinlock64_t  s_registry_lock = SPINLOCK64_INIT;

int net_device_register(net_device_t* dev) {
    if (!dev) return -1;

    uint64_t flags = spinlock64_acquire_irqsave(&s_registry_lock);

    if (s_device_count >= NET_DEVICE_MAX) {
        spinlock64_release_irqrestore(&s_registry_lock, flags);
        serial64_print("[NET_DEV] ERROR: Network device registry full!\n");
        return -1;
    }

    s_devices[s_device_count++] = dev;

    spinlock64_release_irqrestore(&s_registry_lock, flags);

    serial64_printf("[NET_DEV] Registered network device '%s' (MAC %02x:%02x:%02x:%02x:%02x:%02x, MTU: %u)\n",
                    dev->name,
                    dev->mac_addr[0], dev->mac_addr[1], dev->mac_addr[2],
                    dev->mac_addr[3], dev->mac_addr[4], dev->mac_addr[5],
                    dev->mtu);

    return 0;
}

int net_device_unregister(net_device_t* dev) {
    if (!dev) return -1;

    uint64_t flags = spinlock64_acquire_irqsave(&s_registry_lock);
    int found_idx = -1;
    for (uint32_t i = 0; i < s_device_count; i++) {
        if (s_devices[i] == dev) {
            found_idx = (int)i;
            break;
        }
    }

    if (found_idx < 0) {
        spinlock64_release_irqrestore(&s_registry_lock, flags);
        return -1;
    }

    /* Shift remaining devices */
    for (uint32_t i = (uint32_t)found_idx; i + 1 < s_device_count; i++) {
        s_devices[i] = s_devices[i + 1];
    }
    s_devices[--s_device_count] = NULL;

    spinlock64_release_irqrestore(&s_registry_lock, flags);
    serial64_printf("[NET_DEV] Unregistered network device '%s'\n", dev->name);
    return 0;
}

net_device_t* net_device_get_default(void) {
    uint64_t flags = spinlock64_acquire_irqsave(&s_registry_lock);
    net_device_t* dev = (s_device_count > 0) ? s_devices[0] : NULL;
    spinlock64_release_irqrestore(&s_registry_lock, flags);
    return dev;
}

net_device_t* net_device_get_by_name(const char* name) {
    if (!name) return NULL;

    uint64_t flags = spinlock64_acquire_irqsave(&s_registry_lock);
    for (uint32_t i = 0; i < s_device_count; i++) {
        if (strcmp(s_devices[i]->name, name) == 0) {
            net_device_t* dev = s_devices[i];
            spinlock64_release_irqrestore(&s_registry_lock, flags);
            return dev;
        }
    }
    spinlock64_release_irqrestore(&s_registry_lock, flags);
    return NULL;
}

uint32_t net_device_count(void) {
    uint64_t flags = spinlock64_acquire_irqsave(&s_registry_lock);
    uint32_t count = s_device_count;
    spinlock64_release_irqrestore(&s_registry_lock, flags);
    return count;
}

int net_device_set_rx_handler(net_device_t* dev, net_rx_handler_t handler) {
    if (!dev) return -1;
    uint64_t flags = spinlock64_acquire_irqsave(&s_registry_lock);
    dev->rx_handler = handler;
    spinlock64_release_irqrestore(&s_registry_lock, flags);
    return 0;
}

/* ──────────────────────────────────────────────────────────────────────────
   Network Device Registry Verification Suite
   ────────────────────────────────────────────────────────────────────────── */
static int mock_tx(struct net_device* dev, const void* frame, size_t len) {
    (void)frame;
    dev->tx_packets++;
    dev->tx_bytes += len;
    return 0;
}

void net_device_test(void) {
    serial64_print("[NET_DEV-TEST] Starting Network Device abstraction tests...\n");

    static net_device_t mock_dev;
    memset(&mock_dev, 0, sizeof(mock_dev));
    strncpy(mock_dev.name, "mock0", sizeof(mock_dev.name) - 1);
    mock_dev.mac_addr[0] = 0x52;
    mock_dev.mac_addr[1] = 0x54;
    mock_dev.mac_addr[2] = 0x00;
    mock_dev.mac_addr[3] = 0x12;
    mock_dev.mac_addr[4] = 0x34;
    mock_dev.mac_addr[5] = 0x56;
    mock_dev.mtu = 1500;
    mock_dev.link_up = true;
    mock_dev.ops.transmit = mock_tx;

    /* Subtest 1: Device Registration */
    uint32_t count_before = net_device_count();
    int reg_res = net_device_register(&mock_dev);
    if (reg_res != 0 || net_device_count() != count_before + 1) {
        serial64_print("[NET_DEV-TEST] FAIL: Mock device registration failed!\n");
        return;
    }
    serial64_print("[NET_DEV-TEST] Subtest 1 (Device Registration): PASS\n");

    /* Subtest 2: Device Lookup */
    net_device_t* found = net_device_get_by_name("mock0");
    if (found != &mock_dev) {
        serial64_print("[NET_DEV-TEST] FAIL: Lookup by name 'mock0' failed!\n");
        return;
    }
    serial64_print("[NET_DEV-TEST] Subtest 2 (Device Lookup by Name): PASS\n");

    /* Subtest 3: Mock Transmission & Statistics */
    uint8_t test_frame[64] = {0};
    int tx_res = mock_dev.ops.transmit(&mock_dev, test_frame, sizeof(test_frame));
    if (tx_res != 0 || mock_dev.tx_packets != 1 || mock_dev.tx_bytes != 64) {
        serial64_print("[NET_DEV-TEST] FAIL: Mock transmission failed!\n");
        return;
    }
    serial64_print("[NET_DEV-TEST] Subtest 3 (Mock Transmit & Counters): PASS\n");

    /* Subtest 4: Device Unregistration & Cleanup */
    int unreg_res = net_device_unregister(&mock_dev);
    if (unreg_res != 0 || net_device_count() != count_before) {
        serial64_print("[NET_DEV-TEST] FAIL: Unregister mock device failed!\n");
        return;
    }
    serial64_print("[NET_DEV-TEST] Subtest 4 (Device Unregistration): PASS\n");

    serial64_print("[NET_DEV-TEST] ALL NET_DEVICE TESTS PASSED.\n");
}

