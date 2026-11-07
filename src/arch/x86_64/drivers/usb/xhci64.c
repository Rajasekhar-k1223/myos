#include "xhci64.h"
#include "hid/hid64.h"
#include "../../memory/dma64.h"
#include "../../memory/vmm64.h"
#include "../pci64.h"
#include "../serial64.h"
#include "../fbconsole64.h"
#include <string.h>

#define RING_TRB_COUNT 64

static xhci_status_t s_xhci;
static uint64_t      s_cap_base = 0;
static uint64_t      s_op_base  = 0;
static uint64_t      s_rt_base  = 0;
static uint64_t      s_db_base  = 0;

/* DMA Allocations for Controller */
static dma_buffer_t  s_dcbaa_buf;
static dma_buffer_t  s_scratchpad_arr_buf;
static dma_buffer_t  s_scratchpad_pages_buf;
static dma_buffer_t  s_cmd_ring_buf;
static dma_buffer_t  s_evt_ring_buf;
static dma_buffer_t  s_erst_buf;

/* Command Ring State */
static uint32_t      s_cmd_enqueue_idx = 0;
static uint8_t       s_cmd_cycle = 1;

/* Event Ring State */
static uint32_t      s_evt_dequeue_idx = 0;
static uint8_t       s_evt_cycle = 1;

/* Per-Slot DMA Buffers */
typedef struct {
    dma_buffer_t output_ctx;
    dma_buffer_t input_ctx;
    dma_buffer_t ep0_ring;
    dma_buffer_t data_buf;
    uint32_t     ep0_enqueue_idx;
    uint8_t      ep0_cycle;
} xhci_slot_resources_t;

static xhci_slot_resources_t s_slots[XHCI_MAX_SLOTS + 1];

static inline void memory_barrier(void) {
    __asm__ volatile ("mfence" ::: "memory");
}

static inline uint32_t xhci_read32(uint64_t base, uint32_t offset) {
    return *(volatile uint32_t*)(base + offset);
}

static inline void xhci_write32(uint64_t base, uint32_t offset, uint32_t val) {
    *(volatile uint32_t*)(base + offset) = val;
}

static inline uint64_t xhci_read64(uint64_t base, uint32_t offset) {
    uint32_t lo = *(volatile uint32_t*)(base + offset);
    uint32_t hi = *(volatile uint32_t*)(base + offset + 4);
    return ((uint64_t)hi << 32) | lo;
}

static inline void xhci_write64(uint64_t base, uint32_t offset, uint64_t val) {
    *(volatile uint32_t*)(base + offset)     = (uint32_t)val;
    *(volatile uint32_t*)(base + offset + 4) = (uint32_t)(val >> 32);
}

static int xhci_wait_reg(uint64_t base, uint32_t offset, uint32_t mask, uint32_t expected, uint32_t timeout_loops) {
    for (uint32_t i = 0; i < timeout_loops; i++) {
        uint32_t val = xhci_read32(base, offset);
        if ((val & mask) == expected) {
            return 0;
        }
        for (volatile int d = 0; d < 1000; d++);
    }
    s_xhci.timeout_count++;
    return -1;
}

/* ─── BIOS to OS Ownership Handoff ───────────────────────────────────────── */
static void xhci_bios_handoff(void) {
    uint32_t hcc1 = xhci_read32(s_cap_base, XHCI_CAP_HCCPARAMS1);
    uint32_t xecp = (hcc1 >> 16) & 0xFFFF;
    if (xecp == 0) return;

    uint32_t cap_off = xecp << 2;
    while (cap_off != 0 && cap_off < 4096) {
        uint32_t val = xhci_read32(s_cap_base, cap_off);
        uint8_t cap_id = val & 0xFF;
        if (cap_id == 1) { /* USB Legacy Support */
            if (val & (1 << 16)) { /* BIOS Owned */
                serial64_print("[XHCI] Requesting OS ownership handoff from BIOS...\n");
                xhci_write32(s_cap_base, cap_off, val | (1 << 24)); /* OS Owned */
                if (xhci_wait_reg(s_cap_base, cap_off, (1 << 16), 0, 5000) == 0) {
                    serial64_print("[XHCI] BIOS ownership handoff successful.\n");
                } else {
                    serial64_print("[XHCI] WARN: BIOS handoff timeout; proceeding anyway.\n");
                }
            }
            break;
        }
        uint8_t next = (val >> 8) & 0xFF;
        if (next == 0) break;
        cap_off += (next << 2);
    }
}

/* ─── Event Processing (Polling Mode) ────────────────────────────────────── */
static int xhci_poll_event(uint32_t expected_type, xhci_trb_t* out_evt, uint32_t timeout_loops) {
    xhci_trb_t* evt_ring = (xhci_trb_t*)s_evt_ring_buf.virtual_address;

    for (uint32_t t = 0; t < timeout_loops; t++) {
        xhci_trb_t* trb = &evt_ring[s_evt_dequeue_idx];
        uint8_t cycle = trb->control & 1;

        if (cycle == s_evt_cycle) {
            uint32_t type = (trb->control >> 10) & 0x3F;

            if (type == TRB_TYPE_CMD_COMPLETION) s_xhci.commands_completed++;
            else if (type == TRB_TYPE_PORT_CHANGE) s_xhci.port_events++;
            else if (type == TRB_TYPE_XFER_EVENT) s_xhci.transfer_events++;

            if (out_evt) {
                *out_evt = *trb;
            }

            /* Advance Event Ring Dequeue Pointer */
            s_evt_dequeue_idx++;
            if (s_evt_dequeue_idx >= RING_TRB_COUNT) {
                s_evt_dequeue_idx = 0;
                s_evt_cycle ^= 1;
            }

            /* Clear Event Handler Busy (EHB) and update ERDP */
            uint64_t erdp_val = s_evt_ring_buf.physical_address + (s_evt_dequeue_idx * sizeof(xhci_trb_t));
            xhci_write64(s_rt_base, XHCI_RT_ERDP, erdp_val | (1ULL << 3));

            if (expected_type == 0 || type == expected_type) {
                return (int)((trb->status >> 24) & 0xFF); /* Return Completion Code (1 = Success) */
            }
        }
        for (volatile int d = 0; d < 500; d++);
    }
    s_xhci.timeout_count++;
    return -1;
}

/* ─── Send Command on Command Ring ───────────────────────────────────────── */
static int xhci_send_command(xhci_trb_t* cmd, xhci_trb_t* out_evt) {
    xhci_trb_t* ring = (xhci_trb_t*)s_cmd_ring_buf.virtual_address;
    xhci_trb_t* trb = &ring[s_cmd_enqueue_idx];

    trb->parameter = cmd->parameter;
    trb->status    = cmd->status;
    trb->control   = (cmd->control & ~1U) | s_cmd_cycle;

    memory_barrier();

    s_cmd_enqueue_idx++;
    if (s_cmd_enqueue_idx >= (RING_TRB_COUNT - 1)) {
        /* Link TRB */
        xhci_trb_t* link = &ring[RING_TRB_COUNT - 1];
        link->parameter = s_cmd_ring_buf.physical_address;
        link->status    = 0;
        link->control   = (TRB_TYPE_LINK << 10) | (1 << 1) | s_cmd_cycle; /* TC=1 */
        s_cmd_cycle ^= 1;
        s_cmd_enqueue_idx = 0;
    }

    memory_barrier();

    /* Ring Host Controller Doorbell (Slot 0, Target 0) */
    xhci_write32(s_db_base, 0, 0);

    /* Poll for completion event */
    int code = xhci_poll_event(TRB_TYPE_CMD_COMPLETION, out_evt, 10000);
    return code;
}

/* ─── Control Transfer on Endpoint 0 ─────────────────────────────────────── */
int xhci64_control_transfer(uint8_t slot_id, uint8_t req_type, uint8_t request, uint16_t value, uint16_t index, uint16_t length, void* buffer, bool in_dir) {
    if (slot_id == 0 || slot_id > XHCI_MAX_SLOTS) return -1;
    xhci_slot_resources_t* s_res = &s_slots[slot_id];
    if (!s_res->ep0_ring.virtual_address) return -2;

    xhci_trb_t* ep0 = (xhci_trb_t*)s_res->ep0_ring.virtual_address;

    /* Check remaining ring capacity; wrap with link TRB if near end */
    if (s_res->ep0_enqueue_idx >= (RING_TRB_COUNT - 4)) {
        ep0[RING_TRB_COUNT - 1].parameter = s_res->ep0_ring.physical_address;
        ep0[RING_TRB_COUNT - 1].status    = 0;
        ep0[RING_TRB_COUNT - 1].control   = (TRB_TYPE_LINK << 10) | (1 << 1) | s_res->ep0_cycle;
        s_res->ep0_cycle ^= 1;
        s_res->ep0_enqueue_idx = 0;
    }

    uint32_t idx = s_res->ep0_enqueue_idx;

    /* Setup Stage TRB */
    uint64_t setup_data = (uint64_t)req_type |
                          ((uint64_t)request << 8) |
                          ((uint64_t)value << 16) |
                          ((uint64_t)index << 32) |
                          ((uint64_t)length << 48);

    uint8_t trt = (length == 0) ? 0 : (in_dir ? 3 : 2);
    ep0[idx].parameter = setup_data;
    ep0[idx].status    = 8;
    ep0[idx].control   = (TRB_TYPE_SETUP_STAGE << 10) | ((uint32_t)trt << 6) | (1 << 6) | s_res->ep0_cycle;
    idx++;

    /* Data Stage TRB (if length > 0) */
    if (length > 0) {
        if (!in_dir && buffer) {
            memcpy(s_res->data_buf.virtual_address, buffer, length);
        }
        ep0[idx].parameter = s_res->data_buf.physical_address;
        ep0[idx].status    = length;
        ep0[idx].control   = (TRB_TYPE_DATA_STAGE << 10) | (in_dir ? (1 << 16) : 0) | s_res->ep0_cycle;
        idx++;
    }

    /* Status Stage TRB */
    ep0[idx].parameter = 0;
    ep0[idx].status    = 0;
    ep0[idx].control   = (TRB_TYPE_STATUS_STAGE << 10) | (1 << 5) | (!in_dir ? (1 << 16) : 0) | s_res->ep0_cycle;
    idx++;

    s_res->ep0_enqueue_idx = idx;

    memory_barrier();

    /* Ring Doorbell for Slot_ID (Target 1 = EP0) */
    xhci_write32(s_db_base, slot_id * 4, 1);

    /* Poll Event Ring for Transfer Event */
    xhci_trb_t evt_trb;
    int xfer_res = xhci_poll_event(TRB_TYPE_XFER_EVENT, &evt_trb, 20000);
    if (xfer_res == 1) {
        if (in_dir && buffer && length > 0) {
            memcpy(buffer, s_res->data_buf.virtual_address, length);
        }
        return 0;
    }
    return -3;
}

/* ─── Configure Endpoint ─────────────────────────────────────────────────── */
int xhci64_configure_endpoint(uint8_t slot_id, uint8_t ep_addr, uint8_t ep_type, uint16_t max_packet_size, uint8_t interval, dma_buffer_t* ring_buf) {
    if (slot_id == 0 || slot_id > XHCI_MAX_SLOTS || !ring_buf) return -1;
    xhci_slot_resources_t* s_res = &s_slots[slot_id];
    if (!s_res->input_ctx.virtual_address) return -2;

    uint8_t ep_num = ep_addr & 0x0F;
    bool is_in = (ep_addr & 0x80) != 0;
    uint8_t dci = 2 * ep_num + (is_in ? 1 : 0);
    if (dci < 2 || dci > 31) return -3;

    uint32_t* in_ctx = (uint32_t*)s_res->input_ctx.virtual_address;
    in_ctx[0] = 0; /* Drop Flags */
    in_ctx[1] = (1 << 0) | (1 << dci); /* Add Flags: Slot Context (bit 0) and Endpoint DCI */

    /* Update Slot Context Context Entries */
    uint32_t cur_entries = (in_ctx[8] >> 27) & 0x1F;
    if (cur_entries < dci) {
        in_ctx[8] = (in_ctx[8] & ~0xF8000000U) | ((uint32_t)dci << 27);
    }

    /* Configure Endpoint Context DCI at offset 32 * (dci + 1) */
    uint32_t ep_idx = 8 * (dci + 1);
    in_ctx[ep_idx + 0] = ((uint32_t)interval << 16);
    in_ctx[ep_idx + 1] = (3 << 1) | ((uint32_t)ep_type << 3) | ((uint32_t)max_packet_size << 16); /* CErr=3 */
    in_ctx[ep_idx + 2] = (uint32_t)(ring_buf->physical_address | 1); /* DCS = 1 */
    in_ctx[ep_idx + 3] = (uint32_t)(ring_buf->physical_address >> 32);
    in_ctx[ep_idx + 4] = 8; /* Average TRB Length */

    memory_barrier();

    xhci_trb_t cmd_trb;
    memset(&cmd_trb, 0, sizeof(cmd_trb));
    cmd_trb.parameter = s_res->input_ctx.physical_address;
    cmd_trb.control   = (TRB_TYPE_CONFIG_EP << 10) | ((uint32_t)slot_id << 24);

    xhci_trb_t evt_trb;
    int cmd_res = xhci_send_command(&cmd_trb, &evt_trb);
    return (cmd_res == 1) ? 0 : -4;
}

/* ─── Submit Transfer on Endpoint Transfer Ring ──────────────────────────── */
int xhci64_submit_transfer(uint8_t slot_id, uint8_t dci, dma_buffer_t* ring_buf, uint32_t* ring_idx, uint8_t* cycle_state, dma_buffer_t* data_buf, uint16_t length) {
    if (!ring_buf || !ring_idx || !cycle_state || !data_buf) return -1;

    xhci_trb_t* ring = (xhci_trb_t*)ring_buf->virtual_address;
    uint32_t idx = *ring_idx;

    ring[idx].parameter = data_buf->physical_address;
    ring[idx].status    = length;
    ring[idx].control   = (TRB_TYPE_NORMAL << 10) | (1 << 5) | (1 << 2) | *cycle_state; /* IOC=1, ISP=1 */

    idx++;
    if (idx >= (RING_TRB_COUNT - 1)) {
        /* Link TRB */
        ring[RING_TRB_COUNT - 1].parameter = ring_buf->physical_address;
        ring[RING_TRB_COUNT - 1].status    = 0;
        ring[RING_TRB_COUNT - 1].control   = (TRB_TYPE_LINK << 10) | (1 << 1) | *cycle_state;
        *cycle_state ^= 1;
        idx = 0;
    }
    *ring_idx = idx;

    memory_barrier();

    /* Ring Doorbell for slot_id with target DCI */
    xhci_write32(s_db_base, slot_id * 4, dci);
    return 0;
}

/* ─── Non-Blocking Event Check ───────────────────────────────────────────── */
bool xhci64_check_event(xhci_trb_t* out_evt) {
    if (!s_evt_ring_buf.virtual_address) return false;

    xhci_trb_t* evt_ring = (xhci_trb_t*)s_evt_ring_buf.virtual_address;
    volatile xhci_trb_t* trb = &evt_ring[s_evt_dequeue_idx];

    if ((trb->control & 1) != s_evt_cycle) {
        return false; /* No event ready */
    }

    uint8_t type = (uint8_t)((trb->control >> 10) & 0x3F);
    if (type == TRB_TYPE_CMD_COMPLETION) s_xhci.commands_completed++;
    else if (type == TRB_TYPE_PORT_CHANGE) s_xhci.port_events++;
    else if (type == TRB_TYPE_XFER_EVENT) s_xhci.transfer_events++;

    if (out_evt) {
        *out_evt = *trb;
    }

    s_evt_dequeue_idx++;
    if (s_evt_dequeue_idx >= RING_TRB_COUNT) {
        s_evt_dequeue_idx = 0;
        s_evt_cycle ^= 1;
    }

    uint64_t erdp_val = s_evt_ring_buf.physical_address + (s_evt_dequeue_idx * sizeof(xhci_trb_t));
    xhci_write64(s_rt_base, XHCI_RT_ERDP, erdp_val | (1ULL << 3));

    return true;
}

/* ─── Initialize xHCI Controller ─────────────────────────────────────────── */
int xhci64_init(void) {
    memset(&s_xhci, 0, sizeof(s_xhci));
    s_xhci.event_mode  = "POLLING";
    s_xhci.dma_backend = "IDENTITY";

    /* 1. Discover xHCI Controller in PCI Hardware Inventory */
    const pci64_inventory_t* inv = pci64_get_inventory();
    if (!inv || inv->xhci_controllers == 0) {
        serial64_print("[XHCI] No xHCI USB controller found in PCI inventory.\n");
        return -1;
    }

    const pci64_device_t* xhci_pci = NULL;
    uint32_t dev_cnt = pci64_get_device_count();
    for (uint32_t i = 0; i < dev_cnt; i++) {
        const pci64_device_t* d = pci64_get_device(i);
        if (d && d->class_code == 0x0C && d->subclass == 0x03 && d->prog_if == 0x30) {
            xhci_pci = d;
            break;
        }
    }

    if (!xhci_pci || xhci_pci->bar_count == 0 || xhci_pci->bars[0].phys_base == 0) {
        serial64_print("[XHCI] ERROR: xHCI PCI device invalid or missing BAR0!\n");
        return -2;
    }

    s_xhci.present    = true;
    s_xhci.pci_vendor = xhci_pci->vendor_id;
    s_xhci.pci_device = xhci_pci->device_id;

    uint64_t bar0_phys = xhci_pci->bars[0].phys_base;
    serial64_printf("[XHCI] Discovered xHCI at %d:%d.%d (Vendor: 0x%x, Device: 0x%x, BAR0: 0x%x)\n",
                    xhci_pci->bus, xhci_pci->slot, xhci_pci->func,
                    s_xhci.pci_vendor, s_xhci.pci_device, bar0_phys);

    /* 2. Map Controller MMIO Window (64 KiB, Uncacheable) */
    int map_res = vmm64_map_mmio(bar0_phys, 65536, VMM_MMIO_FLAG_UNCACHEABLE, &s_cap_base);
    if (map_res != 0 || s_cap_base == 0) {
        serial64_printf("[XHCI] ERROR: Failed to map MMIO window (phys 0x%x, code %d)\n",
                        bar0_phys, map_res);
        return -3;
    }

    /* 3. Enable PCI Bus Mastering and Memory Space */
    pci64_enable_bus_master(xhci_pci->segment, xhci_pci->bus, xhci_pci->slot, xhci_pci->func);

    /* 4. Parse Capability Registers & Calculate Base Offsets */
    uint8_t caplength = *(volatile uint8_t*)(s_cap_base + XHCI_CAP_CAPLENGTH);
    s_op_base = s_cap_base + caplength;

    s_xhci.hci_version = *(volatile uint16_t*)(s_cap_base + XHCI_CAP_HCIVERSION);
    uint32_t hcsp1 = xhci_read32(s_cap_base, XHCI_CAP_HCSPARAMS1);
    s_xhci.max_slots = (uint8_t)(hcsp1 & 0xFF);
    s_xhci.max_ports = (uint8_t)((hcsp1 >> 24) & 0xFF);
    s_xhci.total_ports = s_xhci.max_ports;

    uint32_t hcsp2 = xhci_read32(s_cap_base, XHCI_CAP_HCSPARAMS2);
    uint32_t scratchpad_bufs = (((hcsp2 >> 21) & 0x1F) << 5) | ((hcsp2 >> 27) & 0x1F);

    uint32_t hcc1 = xhci_read32(s_cap_base, XHCI_CAP_HCCPARAMS1);
    s_xhci.has_64bit_dma = (hcc1 & 1) != 0;
    bool csz = (hcc1 & 4) != 0;

    s_db_base = s_cap_base + (xhci_read32(s_cap_base, XHCI_CAP_DBOFF) & ~3U);
    s_rt_base = s_cap_base + (xhci_read32(s_cap_base, XHCI_CAP_RTSOFF) & ~0x1FU);

    serial64_printf("[XHCI] Capabilities: HCI 0x%x, MaxSlots=%d, MaxPorts=%d, 64-bit DMA=%s, CSZ=%d, Scratchpad=%d\n",
                    s_xhci.hci_version, s_xhci.max_slots, s_xhci.max_ports,
                    s_xhci.has_64bit_dma ? "YES" : "NO", csz ? 64 : 32, scratchpad_bufs);

    /* 5. Perform BIOS Ownership Handoff */
    xhci_bios_handoff();

    /* 6. Wait for Controller Ready (USBSTS.CNR == 0) */
    if (xhci_wait_reg(s_op_base, XHCI_OP_USBSTS, XHCI_STS_CNR, 0, 10000) != 0) {
        serial64_print("[XHCI] ERROR: Controller Not Ready (CNR=1 timeout)\n");
        return -4;
    }

    /* 7. Halt Controller (USBCMD.RS = 0) and wait for HCH = 1 */
    uint32_t cmd = xhci_read32(s_op_base, XHCI_OP_USBCMD);
    if (cmd & XHCI_CMD_RS) {
        xhci_write32(s_op_base, XHCI_OP_USBCMD, cmd & ~XHCI_CMD_RS);
        if (xhci_wait_reg(s_op_base, XHCI_OP_USBSTS, XHCI_STS_HCH, XHCI_STS_HCH, 10000) != 0) {
            serial64_print("[XHCI] WARN: Halt timeout; attempting reset...\n");
        }
    }

    /* 8. Reset Controller (USBCMD.HCRST = 1) */
    serial64_print("[XHCI] Performing Host Controller Reset...\n");
    xhci_write32(s_op_base, XHCI_OP_USBCMD, XHCI_CMD_HCRST);
    if (xhci_wait_reg(s_op_base, XHCI_OP_USBCMD, XHCI_CMD_HCRST, 0, 10000) != 0) {
        serial64_print("[XHCI] ERROR: Controller Reset (HCRST) timeout!\n");
        return -5;
    }
    if (xhci_wait_reg(s_op_base, XHCI_OP_USBSTS, XHCI_STS_CNR, 0, 10000) != 0) {
        serial64_print("[XHCI] ERROR: Controller Ready timeout after reset!\n");
        return -6;
    }
    serial64_print("[XHCI] Host Controller successfully reset and ready.\n");

    /* 9. Program Max Device Slots Enabled in CONFIG */
    uint32_t max_slots_en = s_xhci.max_slots > XHCI_MAX_SLOTS ? XHCI_MAX_SLOTS : s_xhci.max_slots;
    xhci_write32(s_op_base, XHCI_OP_CONFIG, max_slots_en);

    /* 10. Allocate DCBAA (Device Context Base Address Array) */
    uint32_t dcbaa_entries = max_slots_en + 1;
    uint32_t dcbaa_size = dcbaa_entries * sizeof(uint64_t);
    if (dcbaa_size < 2048) dcbaa_size = 2048;

    if (dma64_alloc(dcbaa_size, 2048, DMA_MAX_32BIT_ADDR, DMA_FLAG_ZERO, &s_dcbaa_buf) != 0) {
        serial64_print("[XHCI] ERROR: Failed to allocate DCBAA DMA buffer!\n");
        return -7;
    }
    uint64_t* dcbaa = (uint64_t*)s_dcbaa_buf.virtual_address;

    /* 11. Allocate Scratchpad Buffers if required */
    if (scratchpad_bufs > 0) {
        dma64_alloc(scratchpad_bufs * sizeof(uint64_t), 64, DMA_MAX_32BIT_ADDR, DMA_FLAG_ZERO, &s_scratchpad_arr_buf);
        dma64_alloc(scratchpad_bufs * 4096ULL, 4096, DMA_MAX_32BIT_ADDR, DMA_FLAG_ZERO, &s_scratchpad_pages_buf);
        uint64_t* s_arr = (uint64_t*)s_scratchpad_arr_buf.virtual_address;
        for (uint32_t i = 0; i < scratchpad_bufs; i++) {
            s_arr[i] = s_scratchpad_pages_buf.physical_address + (i * 4096ULL);
        }
        dcbaa[0] = s_scratchpad_arr_buf.physical_address;
    }

    xhci_write64(s_op_base, XHCI_OP_DCBAAP, s_dcbaa_buf.physical_address);

    /* 12. Allocate Command Ring */
    s_cmd_enqueue_idx = 0;
    s_cmd_cycle = 1;
    if (dma64_alloc(RING_TRB_COUNT * sizeof(xhci_trb_t), 64, DMA_MAX_32BIT_ADDR, DMA_FLAG_ZERO, &s_cmd_ring_buf) != 0) {
        serial64_print("[XHCI] ERROR: Failed to allocate Command Ring DMA buffer!\n");
        return -8;
    }
    /* Initialize Link TRB at end of Command Ring */
    xhci_trb_t* cmd_ring = (xhci_trb_t*)s_cmd_ring_buf.virtual_address;
    cmd_ring[RING_TRB_COUNT - 1].parameter = s_cmd_ring_buf.physical_address;
    cmd_ring[RING_TRB_COUNT - 1].status    = 0;
    cmd_ring[RING_TRB_COUNT - 1].control   = (TRB_TYPE_LINK << 10) | (1 << 1); /* TC=1 */

    xhci_write64(s_op_base, XHCI_OP_CRCR, s_cmd_ring_buf.physical_address | s_cmd_cycle);

    /* 13. Allocate Event Ring and Event Ring Segment Table (ERST) */
    s_evt_dequeue_idx = 0;
    s_evt_cycle = 1;
    if (dma64_alloc(RING_TRB_COUNT * sizeof(xhci_trb_t), 64, DMA_MAX_32BIT_ADDR, DMA_FLAG_ZERO, &s_evt_ring_buf) != 0 ||
        dma64_alloc(sizeof(xhci_erst_entry_t), 64, DMA_MAX_32BIT_ADDR, DMA_FLAG_ZERO, &s_erst_buf) != 0) {
        serial64_print("[XHCI] ERROR: Failed to allocate Event Ring / ERST DMA buffer!\n");
        return -9;
    }

    xhci_erst_entry_t* erst = (xhci_erst_entry_t*)s_erst_buf.virtual_address;
    erst[0].ring_segment_base_address = s_evt_ring_buf.physical_address;
    erst[0].ring_segment_size         = RING_TRB_COUNT;

    xhci_write32(s_rt_base, XHCI_RT_ERSTSZ, 1);
    xhci_write64(s_rt_base, XHCI_RT_ERSTBA, s_erst_buf.physical_address);
    xhci_write64(s_rt_base, XHCI_RT_ERDP, s_evt_ring_buf.physical_address | (1ULL << 3)); /* EHB clear */

    /* 14. Start Controller (USBCMD.RS = 1) */
    serial64_print("[XHCI] Starting Host Controller...\n");
    xhci_write32(s_op_base, XHCI_OP_USBCMD, XHCI_CMD_RS);
    if (xhci_wait_reg(s_op_base, XHCI_OP_USBSTS, XHCI_STS_HCH, 0, 10000) != 0) {
        serial64_print("[XHCI] ERROR: Controller failed to start (HCH=1 timeout)!\n");
        return -10;
    }
    s_xhci.running = true;
    serial64_print("[XHCI] Controller RUNNING (USBCMD.RS=1, USBSTS.HCH=0).\n");

    /* 15. Root Port Discovery & Device Enumeration */
    for (uint32_t p = 1; p <= s_xhci.max_ports && p <= XHCI_MAX_PORTS; p++) {
        uint32_t portsc_off = XHCI_OP_PORTSC_BASE + (p - 1) * 0x10;
        uint32_t portsc = xhci_read32(s_op_base, portsc_off);

        s_xhci.ports[p - 1].port_num = p;

        if (portsc & XHCI_PORTSC_CCS) {
            s_xhci.connected_ports++;
            s_xhci.ports[p - 1].connected = true;

            serial64_printf("[XHCI] Port %d: Device connected (PORTSC: 0x%x). Resetting port...\n", p, portsc);

            /* Reset Port: write PR=1, preserve PP=1, do not clear change bits */
            xhci_write32(s_op_base, portsc_off, (portsc & ~0x01FE0000U) | XHCI_PORTSC_PR | XHCI_PORTSC_PP);

            /* Wait for reset completion (PR clears) */
            for (int r = 0; r < 200; r++) {
                portsc = xhci_read32(s_op_base, portsc_off);
                if ((portsc & XHCI_PORTSC_PR) == 0 && (portsc & (XHCI_PORTSC_PED | XHCI_PORTSC_PRC))) {
                    break;
                }
                for (volatile int d = 0; d < 1000; d++);
            }

            /* Clear port change bits by writing 1 */
            xhci_write32(s_op_base, portsc_off, portsc | XHCI_PORTSC_PRC | XHCI_PORTSC_CSC);

            uint8_t speed = (portsc & XHCI_PORTSC_SPEED_MASK) >> XHCI_PORTSC_SPEED_SHIFT;
            s_xhci.ports[p - 1].speed = speed;
            if (speed >= 4) {
                s_xhci.usb3_ports++;
                s_xhci.ports[p - 1].is_usb3 = true;
            } else {
                s_xhci.usb2_ports++;
                s_xhci.ports[p - 1].is_usb3 = false;
            }

            const char* speed_str = (speed == 1 ? "Full (12 Mbps)" :
                                     (speed == 2 ? "Low (1.5 Mbps)" :
                                     (speed == 3 ? "High (480 Mbps)" :
                                     (speed == 4 ? "SuperSpeed (5 Gbps)" : "Unknown"))));

            serial64_printf("[XHCI] Port %d reset complete: Speed=%s, Enabled=%s (PORTSC: 0x%x)\n",
                            p, speed_str, (portsc & XHCI_PORTSC_PED) ? "YES" : "NO", portsc);

            s_xhci.devices_detected++;

            /* ─── USB Device Enumeration Pipeline ────────────────────────── */
            /* Step A: Issue Enable Slot Command */
            xhci_trb_t cmd_trb;
            memset(&cmd_trb, 0, sizeof(cmd_trb));
            cmd_trb.control = (TRB_TYPE_ENABLE_SLOT << 10);

            xhci_trb_t evt_trb;
            int cmd_res = xhci_send_command(&cmd_trb, &evt_trb);
            uint8_t slot_id = (uint8_t)((evt_trb.control >> 24) & 0xFF);

            if (cmd_res == 1 && slot_id > 0 && slot_id <= XHCI_MAX_SLOTS) {
                serial64_printf("[XHCI] Enable Slot SUCCESS: Assigned Slot ID %d\n", slot_id);

                xhci_slot_resources_t* s_res = &s_slots[slot_id];

                /* Step B: Allocate Output Context & Input Context */
                dma64_alloc(2048, 64, DMA_MAX_32BIT_ADDR, DMA_FLAG_ZERO, &s_res->output_ctx);
                dma64_alloc(2048, 64, DMA_MAX_32BIT_ADDR, DMA_FLAG_ZERO, &s_res->input_ctx);
                dma64_alloc(RING_TRB_COUNT * sizeof(xhci_trb_t), 64, DMA_MAX_32BIT_ADDR, DMA_FLAG_ZERO, &s_res->ep0_ring);
                dma64_alloc(512, 64, DMA_MAX_32BIT_ADDR, DMA_FLAG_ZERO, &s_res->data_buf);

                s_res->ep0_enqueue_idx = 0;
                s_res->ep0_cycle = 1;

                /* Link TRB on EP0 Ring */
                xhci_trb_t* ep0_ring = (xhci_trb_t*)s_res->ep0_ring.virtual_address;
                ep0_ring[RING_TRB_COUNT - 1].parameter = s_res->ep0_ring.physical_address;
                ep0_ring[RING_TRB_COUNT - 1].status    = 0;
                ep0_ring[RING_TRB_COUNT - 1].control   = (TRB_TYPE_LINK << 10) | (1 << 1); /* TC=1 */

                /* Register Output Context in DCBAA */
                dcbaa[slot_id] = s_res->output_ctx.physical_address;

                /* Format Input Context (CSZ=0 format) */
                uint32_t* in_ctx = (uint32_t*)s_res->input_ctx.virtual_address;
                in_ctx[1] = 0x03; /* Add Flags: Slot Context (bit 0) and EP0 Context (bit 1) */

                /* Slot Context at offset 32 bytes (indices 8..15) */
                in_ctx[8]  = (1 << 27) | ((uint32_t)speed << 20); /* 1 Context Entry, Speed */
                in_ctx[9]  = (p << 16);                            /* Root Hub Port Number */

                /* EP0 Context at offset 64 bytes (indices 16..23) */
                uint32_t max_packet = (speed == 4 ? 512 : (speed == 3 ? 64 : 8));
                in_ctx[17] = (max_packet << 16) | (4 << 3) | (3 << 1); /* MaxPacket, Type=4 (Control), CErr=3 */
                in_ctx[18] = (uint32_t)s_res->ep0_ring.physical_address | 1; /* TR Dequeue Pointer Low | DCS=1 */
                in_ctx[19] = (uint32_t)(s_res->ep0_ring.physical_address >> 32);
                in_ctx[20] = 8; /* Average TRB Length */

                memory_barrier();

                /* Step C: Issue Address Device Command */
                memset(&cmd_trb, 0, sizeof(cmd_trb));
                cmd_trb.parameter = s_res->input_ctx.physical_address;
                cmd_trb.control   = (TRB_TYPE_ADDRESS_DEV << 10) | ((uint32_t)slot_id << 24);

                cmd_res = xhci_send_command(&cmd_trb, &evt_trb);
                if (cmd_res == 1) {
                    serial64_printf("[XHCI] Address Device SUCCESS on Slot %d\n", slot_id);

                    /* Step D: Request 18-byte Device Descriptor via Control Transfer */
                    usb_device_descriptor_t desc;
                    int xfer_res = xhci64_control_transfer(slot_id, 0x80, 0x06, 0x0100, 0, 18, &desc, true);
                    if (xfer_res == 0) {
                        serial64_printf("[USB] Enumerated Device: Vendor=0x%x, Product=0x%x, Class=0x%x (Sub=0x%x, Proto=0x%x, Pkts=%d)\n",
                                        desc.idVendor, desc.idProduct, desc.bDeviceClass,
                                        desc.bDeviceSubClass, desc.bDeviceProtocol, desc.bMaxPacketSize0);

                        if (s_xhci.devices_enumerated < XHCI_MAX_DEVICES) {
                            xhci_device_info_t* dev = &s_xhci.devices[s_xhci.devices_enumerated++];
                            dev->slot_id         = slot_id;
                            dev->port_num        = (uint8_t)p;
                            dev->speed           = speed;
                            dev->vendor_id       = desc.idVendor;
                            dev->product_id      = desc.idProduct;
                            dev->device_class    = desc.bDeviceClass;
                            dev->subclass        = desc.bDeviceSubClass;
                            dev->protocol        = desc.bDeviceProtocol;
                            dev->max_packet_size = desc.bMaxPacketSize0;
                            dev->enumerated      = true;
                        }

                        /* Step E: Probe and Attach HID Drivers */
                        hid64_attach_device(slot_id, (uint8_t)p);
                    } else {
                        serial64_printf("[XHCI] WARN: Transfer Event error on Slot %d (Code: %d)\n", slot_id, xfer_res);
                        s_xhci.failed_devices++;
                    }
                } else {
                    serial64_printf("[XHCI] WARN: Address Device failed on Slot %d (Code: %d)\n", slot_id, cmd_res);
                    s_xhci.failed_devices++;
                }
            } else {
                serial64_printf("[XHCI] WARN: Enable Slot failed (Code: %d)\n", cmd_res);
                s_xhci.failed_devices++;
            }
        }
    }

    return 0;
}

bool xhci64_is_active(void) {
    return s_xhci.running;
}

const xhci_status_t* xhci64_get_status(void) {
    return &s_xhci;
}

void xhci64_print_diagnostics(void) {
    dma64_stats_t dma_st;
    dma64_get_stats(&dma_st);

    serial64_print("\nELSEA OS – USB xHCI Subsystem\n");
    serial64_print("================================\n\n");

    serial64_print("PCI:\n");
    serial64_printf("  xHCI Controllers: %d\n", s_xhci.present ? 1 : 0);
    serial64_printf("  Controller Vendor: 0x%x\n", s_xhci.pci_vendor);
    serial64_printf("  Controller Device: 0x%x\n\n", s_xhci.pci_device);

    serial64_print("Controller:\n");
    serial64_printf("  Hardware Version: 0x%x\n", s_xhci.hci_version);
    serial64_printf("  Running: %s\n", s_xhci.running ? "YES" : "NO");
    serial64_printf("  Max Slots: %d\n", s_xhci.max_slots);
    serial64_printf("  Max Ports: %d\n", s_xhci.max_ports);
    serial64_printf("  64-bit DMA: %s\n", s_xhci.has_64bit_dma ? "YES" : "NO");
    serial64_printf("  DMA Backend: %s\n\n", s_xhci.dma_backend);

    serial64_print("DMA:\n");
    serial64_printf("  Active Buffers: %d\n", dma_st.active_buffers);
    serial64_printf("  Active Bytes: %d\n", (uint32_t)dma_st.active_bytes);
    serial64_printf("  Allocation Failures: %d\n\n", dma_st.allocation_failures);

    serial64_print("USB Ports:\n");
    serial64_printf("  Total Ports: %d\n", s_xhci.total_ports);
    serial64_printf("  Connected Ports: %d\n", s_xhci.connected_ports);
    serial64_printf("  USB 2.0 Ports: %d\n", s_xhci.usb2_ports);
    serial64_printf("  USB 3.x Ports: %d\n\n", s_xhci.usb3_ports);

    serial64_print("Enumeration:\n");
    serial64_printf("  Devices Detected: %d\n", s_xhci.devices_detected);
    serial64_printf("  Devices Enumerated: %d\n", s_xhci.devices_enumerated);
    serial64_printf("  Failed Devices: %d\n\n", s_xhci.failed_devices);

    serial64_print("Event Processing:\n");
    serial64_printf("  Mode: %s\n", s_xhci.event_mode);
    serial64_printf("  Commands Completed: %d\n", s_xhci.commands_completed);
    serial64_printf("  Port Events: %d\n", s_xhci.port_events);
    serial64_printf("  Transfer Events: %d\n", s_xhci.transfer_events);
    serial64_printf("  Timeout Count: %d\n\n", s_xhci.timeout_count);

    bool pass = s_xhci.running && (s_xhci.connected_ports == 0 || s_xhci.devices_enumerated > 0);
    serial64_printf("USB Controller: %s\n", pass ? "PASS" : "PARTIAL");
    serial64_print("================================\n\n");
}

void xhci64_test(void) {
    serial64_print("[TEST-XHCI] Running USB xHCI Verification Suite...\n");

    /* Test 1: Active Controller Running State */
    if (s_xhci.present && s_xhci.running) {
        serial64_print("[TEST-XHCI 1] PASS: xHCI Host Controller active and running\n");
    } else {
        serial64_print("[TEST-XHCI 1] FAIL: Controller not active or not running\n");
    }

    /* Test 2: Capability Register Validation */
    if (s_xhci.max_ports > 0 && s_xhci.max_slots > 0) {
        serial64_printf("[TEST-XHCI 2] PASS: Valid capability geometry (Ports: %d, Slots: %d)\n",
                        s_xhci.max_ports, s_xhci.max_slots);
    } else {
        serial64_print("[TEST-XHCI 2] FAIL: Invalid capability geometry\n");
    }

    /* Test 3: Root Port Discovery */
    if (s_xhci.total_ports > 0) {
        serial64_printf("[TEST-XHCI 3] PASS: Root ports discovered (Total: %d, Connected: %d)\n",
                        s_xhci.total_ports, s_xhci.connected_ports);
    } else {
        serial64_print("[TEST-XHCI 3] FAIL: Zero root ports discovered\n");
    }

    /* Test 4: Device Enumeration Verification */
    if (s_xhci.connected_ports == 0 || s_xhci.devices_enumerated > 0) {
        serial64_printf("[TEST-XHCI 4] PASS: Device enumeration verified (%d devices enumerated)\n",
                        s_xhci.devices_enumerated);
    } else {
        serial64_printf("[TEST-XHCI 4] FAIL: Devices connected (%d) but 0 enumerated\n", s_xhci.connected_ports);
    }

    serial64_print("[TEST-XHCI] Verification Complete.\n");
}

