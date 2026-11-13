#ifndef ELSEA_X86_64_DEVICE_RESOURCE64_H
#define ELSEA_X86_64_DEVICE_RESOURCE64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef enum {
    RES_TYPE_NONE = 0,
    RES_TYPE_MMIO = 1,
    RES_TYPE_IRQ  = 2,
    RES_TYPE_DMA  = 3,
    RES_TYPE_BAR  = 4
} dev_resource_type_t;

/* MMIO Descriptor */
typedef struct {
    uint64_t phys_base;
    uint64_t length;
    uint64_t virt_addr;
    uint32_t cache_policy;  /* 0=Default, 1=Uncacheable, 2=Write-Combining */
    bool     is_allocated;
} res_mmio_t;

/* IRQ Descriptor */
typedef struct {
    uint32_t vector;
    uint32_t gsi;
    uint8_t  controller;    /* 0=IOAPIC, 1=LAPIC, 2=Legacy PIC */
    uint8_t  trigger_mode;  /* 0=Edge, 1=Level */
    uint8_t  polarity;      /* 0=Active-High, 1=Active-Low */
    bool     registered;
} res_irq_t;

/* DMA Descriptor */
typedef struct {
    uint64_t phys_addr;
    uint64_t length;
    uint32_t alignment;
    uint8_t  address_width; /* 32 or 64 bits */
    bool     is_allocated;
    /* NOTE: Software ownership tracking only. Bus-master DMA runs without hardware IOMMU isolation. */
} res_dma_t;

/* PCI BAR Descriptor */
typedef struct {
    uint8_t  bar_index;
    uint8_t  bar_type;      /* 0=Memory, 1=IO */
    uint64_t base_addr;
    uint64_t size;
    bool     is_prefetchable;
    bool     is_64bit;
} res_bar_t;

/* Unified Device Resource Entry */
typedef struct {
    uint32_t            resource_id;    /* Global resource table index */
    uint32_t            owner_dev_id;   /* ID of owning device */
    dev_resource_type_t type;
    char                name[32];       /* e.g. "MMIO BAR0", "RX Ring DMA" */
    bool                in_use;
    bool                is_released;

    union {
        res_mmio_t mmio;
        res_irq_t  irq;
        res_dma_t  dma;
        res_bar_t  bar;
    } u;
} device_resource_t;

/* Validation and overlap helper prototypes */
static inline bool res_check_overlap(uint64_t base1, uint64_t len1, uint64_t base2, uint64_t len2) {
    /* Guard against integer overflow */
    if (base1 + len1 < base1 || base2 + len2 < base2) return true;
    return (base1 < (base2 + len2)) && ((base1 + len1) > base2);
}

#endif /* ELSEA_X86_64_DEVICE_RESOURCE64_H */
