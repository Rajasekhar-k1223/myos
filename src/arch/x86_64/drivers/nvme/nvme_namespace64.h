#ifndef ELSEA_ARCH_X86_64_NVME_NAMESPACE64_H
#define ELSEA_ARCH_X86_64_NVME_NAMESPACE64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "nvme_queue64.h"

/* 4096-byte Controller Identify Data Structure */
typedef struct __attribute__((packed)) {
    uint16_t vid;
    uint16_t ssvid;
    char     sn[20];
    char     mn[40];
    char     fr[8];
    uint8_t  rab;
    uint8_t  ieee[3];
    uint8_t  cmic;
    uint8_t  mdts;
    uint16_t cntlid;
    uint32_t ver;
    uint32_t rtd3r;
    uint32_t rtd3e;
    uint32_t oaes;
    uint8_t  reserved1[192];
    uint16_t oacs;
    uint8_t  acl;
    uint8_t  aerl;
    uint8_t  frmw;
    uint8_t  lpa;
    uint8_t  elpe;
    uint8_t  npss;
    uint8_t  avscc;
    uint8_t  apsta;
    uint16_t wctemp;
    uint16_t cctemp;
    uint8_t  reserved2[242];
    uint8_t  sqes;
    uint8_t  cqes;
    uint16_t maxcmd;
    uint32_t nn;
    uint16_t oncs;
    uint16_t fuses;
    uint8_t  fna;
    uint8_t  vwc;
    uint16_t awun;
    uint16_t awupf;
    uint8_t  nvscc;
    uint8_t  reserved3[173];
    uint8_t  reserved4[1344];
    uint8_t  vendor_specific[1024];
} nvme_id_controller_t;

typedef struct __attribute__((packed)) {
    uint16_t ms;
    uint8_t  lbads;
    uint8_t  rp;
} nvme_lbaf_t;

/* 4096-byte Namespace Identify Data Structure */
typedef struct __attribute__((packed)) {
    uint64_t    nsze;
    uint64_t    ncap;
    uint64_t    nuse;
    uint8_t     nsfeat;
    uint8_t     nlbaf;
    uint8_t     flbas;
    uint8_t     mc;
    uint8_t     dpc;
    uint8_t     dps;
    uint8_t     nmic;
    uint8_t     rescap;
    uint8_t     fpi;
    uint8_t     reserved1;
    uint16_t    nawun;
    uint16_t    nawupf;
    uint16_t    nacwu;
    uint16_t    nabsn;
    uint16_t    nabo;
    uint16_t    nabspf;
    uint8_t     reserved2[40];
    uint8_t     nguid[16];
    uint64_t    eui64;
    nvme_lbaf_t lbaf[16];
    uint8_t     reserved3[192];
    uint8_t     vendor_specific[3712];
} nvme_id_namespace_t;

typedef struct {
    uint32_t nsid;
    uint64_t block_count;
    uint32_t block_size;
    uint64_t capacity_bytes;
    bool     active;
} nvme_namespace_t;

int nvme_identify_controller(nvme_queue_pair_t* admin_qp, nvme_id_controller_t* out_id);
int nvme_identify_namespace(nvme_queue_pair_t* admin_qp, uint32_t nsid, nvme_namespace_t* out_ns);

#endif /* ELSEA_ARCH_X86_64_NVME_NAMESPACE64_H */

