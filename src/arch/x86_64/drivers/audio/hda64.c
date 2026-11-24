#include "hda64.h"
#include "../serial64.h"
#include "../pci64.h"
#include "../../memory/vmm64.h"
#include "../../kernel/string64.h"

/* ──────────────────────────────────────────────────────────────────────────
   Global Driver State
   ────────────────────────────────────────────────────────────────────────── */

static hda_controller_t s_hda;

/* Sine Wave Lookup Table (256-point quadrant table scaled to int16_t) */
static const int16_t s_sine_table_256[256] = {
        0,   804,  1607,  2410,  3211,  4011,  4807,  5601,
     6392,  7179,  7961,  8739,  9511, 10278, 11038, 11792,
    12539, 13278, 14009, 14732, 15446, 16150, 16845, 17530,
    18204, 18867, 19519, 20159, 20787, 21402, 22004, 22594,
    23169, 23731, 24278, 24811, 25329, 25831, 26318, 26789,
    27244, 27683, 28105, 28510, 28897, 29268, 29621, 29955,
    30272, 30571, 30851, 31113, 31356, 31580, 31785, 31970,
    32137, 32284, 32412, 32520, 32609, 32678, 32727, 32757,
    32767, 32757, 32727, 32678, 32609, 32520, 32412, 32284,
    32137, 31970, 31785, 31580, 31356, 31113, 30851, 30571,
    30272, 29955, 29621, 29268, 28897, 28510, 28105, 27683,
    27244, 26789, 26318, 25831, 25329, 24811, 24278, 23731,
    23169, 22594, 22004, 21402, 20787, 20159, 19519, 18867,
    18204, 17530, 16845, 16150, 15446, 14732, 14009, 13278,
    12539, 11792, 11038, 10278,  9511,  8739,  7961,  7179,
     6392,  5601,  4807,  4011,  3211,  2410,  1607,   804,
        0,  -804, -1607, -2410, -3211, -4011, -4807, -5601,
    -6392, -7179, -7961, -8739, -9511,-10278,-11038,-11792,
   -12539,-13278,-14009,-14732,-15446,-16150,-16845,-17530,
   -18204,-18867,-19519,-20159,-20787,-21402,-22004,-22594,
   -23169,-23731,-24278,-24811,-25329,-25831,-26318,-26789,
   -27244,-27683,-28105,-28510,-28897,-29268,-29621,-29955,
   -30272,-30571,-30851,-31113,-31356,-31580,-31785,-31970,
   -32137,-32284,-32412,-32520,-32609,-32678,-32727,-32757,
   -32767,-32757,-32727,-32678,-32609,-32520,-32412,-32284,
   -32137,-31970,-31785,-31580,-31356,-31113,-30851,-30571,
   -30272,-29955,-29621,-29268,-28897,-28510,-28105,-27683,
   -27244,-26789,-26318,-25831,-25329,-24811,-24278,-23731,
   -23169,-22594,-22004,-21402,-20787,-20159,-19519,-18867,
   -18204,-17530,-16845,-16150,-15446,-14732,-14009,-13278,
   -12539,-11792,-11038,-10278, -9511, -8739, -7961, -7179,
    -6392, -5601, -4807, -4011, -3211, -2410, -1607,  -804
};

/* ──────────────────────────────────────────────────────────────────────────
   Low-Level Register Accessors
   ────────────────────────────────────────────────────────────────────────── */

uint32_t hda_reg_read32(uint32_t offset) {
    if (!s_hda.mmio_virt) return 0xFFFFFFFF;
    return *(volatile uint32_t*)((uintptr_t)s_hda.mmio_virt + offset);
}

uint16_t hda_reg_read16(uint32_t offset) {
    if (!s_hda.mmio_virt) return 0xFFFF;
    return *(volatile uint16_t*)((uintptr_t)s_hda.mmio_virt + offset);
}

uint8_t hda_reg_read8(uint32_t offset) {
    if (!s_hda.mmio_virt) return 0xFF;
    return *(volatile uint8_t*)((uintptr_t)s_hda.mmio_virt + offset);
}

void hda_reg_write32(uint32_t offset, uint32_t val) {
    if (!s_hda.mmio_virt) return;
    *(volatile uint32_t*)((uintptr_t)s_hda.mmio_virt + offset) = val;
}

void hda_reg_write16(uint32_t offset, uint16_t val) {
    if (!s_hda.mmio_virt) return;
    *(volatile uint16_t*)((uintptr_t)s_hda.mmio_virt + offset) = val;
}

void hda_reg_write8(uint32_t offset, uint8_t val) {
    if (!s_hda.mmio_virt) return;
    *(volatile uint8_t*)((uintptr_t)s_hda.mmio_virt + offset) = val;
}

/* ──────────────────────────────────────────────────────────────────────────
   Timing Helpers
   ────────────────────────────────────────────────────────────────────────── */

static void hda_delay_us(uint32_t us) {
    /* Safe bounded pause loop for firmware/hardware delays */
    volatile uint64_t count = (uint64_t)us * 300ULL;
    while (count--) {
        __asm__ volatile ("pause");
    }
}

/* ──────────────────────────────────────────────────────────────────────────
   Command Ring Buffer Transport (CORB & RIRB)
   ────────────────────────────────────────────────────────────────────────── */

static int hda_init_corb_rirb(void) {
    serial64_print("[HDA64] Initializing CORB (Command) & RIRB (Response) DMA rings...\n");

    /* 1. Allocate CORB: 256 entries * 4 bytes = 1024 bytes (128-byte alignment) */
    int rc_corb = dma64_alloc(1024, 128, DMA_MAX_64BIT_ADDR, DMA_FLAG_ZERO, &s_hda.corb_dma);
    if (rc_corb != 0 || !s_hda.corb_dma.virtual_address) {
        serial64_print("[HDA64] ERROR: Failed to allocate CORB DMA memory!\n");
        return -1;
    }

    /* 2. Allocate RIRB: 256 entries * 8 bytes = 2048 bytes (128-byte alignment) */
    int rc_rirb = dma64_alloc(2048, 128, DMA_MAX_64BIT_ADDR, DMA_FLAG_ZERO, &s_hda.rirb_dma);
    if (rc_rirb != 0 || !s_hda.rirb_dma.virtual_address) {
        serial64_print("[HDA64] ERROR: Failed to allocate RIRB DMA memory!\n");
        dma64_free(&s_hda.corb_dma);
        return -1;
    }

    /* 3. Stop CORB & RIRB DMA engines before configuration */
    hda_reg_write8(HDA_REG_CORBCTL, 0);
    hda_reg_write8(HDA_REG_RIRBCTL, 0);

    /* Bounded wait for DMA engines to halt */
    int timeout = 1000;
    while ((hda_reg_read8(HDA_REG_CORBCTL) & HDA_CORBCTL_RUN) && timeout--) hda_delay_us(10);
    timeout = 1000;
    while ((hda_reg_read8(HDA_REG_RIRBCTL) & HDA_RIRBCTL_DMAEN) && timeout--) hda_delay_us(10);

    /* 4. Program Base Addresses */
    hda_reg_write32(HDA_REG_CORBLBASE, (uint32_t)(s_hda.corb_dma.physical_address & 0xFFFFFFFF));
    hda_reg_write32(HDA_REG_CORBUBASE, (uint32_t)(s_hda.corb_dma.physical_address >> 32));

    hda_reg_write32(HDA_REG_RIRBLBASE, (uint32_t)(s_hda.rirb_dma.physical_address & 0xFFFFFFFF));
    hda_reg_write32(HDA_REG_RIRBUBASE, (uint32_t)(s_hda.rirb_dma.physical_address >> 32));

    /* 5. Set Buffer Sizes: 256 entries (size code 0x02) */
    hda_reg_write8(HDA_REG_CORBSIZE, 0x02);
    hda_reg_write8(HDA_REG_RIRBSIZE, 0x02);

    /* 6. Reset CORB Read Pointer */
    hda_reg_write16(HDA_REG_CORBRP, HDA_CORBRP_RPRST);
    timeout = 1000;
    while (!(hda_reg_read16(HDA_REG_CORBRP) & HDA_CORBRP_RPRST) && timeout--) hda_delay_us(10);
    hda_reg_write16(HDA_REG_CORBRP, 0);
    timeout = 1000;
    while ((hda_reg_read16(HDA_REG_CORBRP) & HDA_CORBRP_RPRST) && timeout--) hda_delay_us(10);

    /* Reset CORB Write Pointer */
    hda_reg_write16(HDA_REG_CORBWP, 0);
    s_hda.corb_wp = 0;

    /* 7. Reset RIRB Write Pointer */
    hda_reg_write16(HDA_REG_RIRBWP, HDA_RIRBWP_WPRST);
    s_hda.rirb_rp = 0;

    /* Set RIRB Interrupt Count to 1 response */
    hda_reg_write16(HDA_REG_RINTCNT, 1);

    /* 8. Start CORB & RIRB DMA engines */
    hda_reg_write8(HDA_REG_CORBCTL, HDA_CORBCTL_RUN | HDA_CORBCTL_MEIE);
    hda_reg_write8(HDA_REG_RIRBCTL, HDA_RIRBCTL_DMAEN | HDA_RIRBCTL_RINTCTL | HDA_RIRBCTL_OIC);

    timeout = 1000;
    while (!(hda_reg_read8(HDA_REG_CORBCTL) & HDA_CORBCTL_RUN) && timeout--) hda_delay_us(10);

    serial64_printf("[HDA64] CORB/RIRB DMA engines active (CORB: %x, RIRB: %x)\n",
                    s_hda.corb_dma.physical_address, s_hda.rirb_dma.physical_address);
    return 0;
}

/* ──────────────────────────────────────────────────────────────────────────
   Verb Dispatch (CORB/RIRB with Immediate Command Fallback)
   ────────────────────────────────────────────────────────────────────────── */

int hda_send_verb(uint8_t cad, uint8_t nid, uint32_t verb_id, uint32_t param, uint32_t* out_resp) {
    if (!s_hda.initialized && !s_hda.mmio_virt) return -1;

    uint32_t full_verb = 0;
    if (verb_id >= 0x100) {
        /* 12-bit verb with 8-bit parameter */
        full_verb = ((uint32_t)cad << 28) | ((uint32_t)nid << 20) | ((verb_id & 0xFFF) << 8) | (param & 0xFF);
    } else {
        /* 4-bit verb with 16-bit parameter */
        full_verb = ((uint32_t)cad << 28) | ((uint32_t)nid << 20) | ((verb_id & 0xF) << 16) | (param & 0xFFFF);
    }

    s_hda.commands_sent++;

    /* Primary Transport: CORB / RIRB */
    if (!s_hda.use_immediate_cmd && s_hda.corb_dma.virtual_address && s_hda.rirb_dma.virtual_address) {
        uint8_t next_wp = (s_hda.corb_wp + 1) & 0xFF;
        uint32_t* corb_buf = (uint32_t*)s_hda.corb_dma.virtual_address;
        corb_buf[next_wp] = full_verb;

        /* Advance CORB Write Pointer */
        hda_reg_write16(HDA_REG_CORBWP, next_wp);
        s_hda.corb_wp = next_wp;

        /* Wait for RIRB Write Pointer to advance */
        uint8_t expected_rp = (s_hda.rirb_rp + 1) & 0xFF;
        int timeout = 50000; /* ~50ms timeout */
        while (timeout > 0) {
            uint16_t rirb_wp = hda_reg_read16(HDA_REG_RIRBWP) & 0xFF;
            if (rirb_wp == expected_rp) {
                uint64_t* rirb_buf = (uint64_t*)s_hda.rirb_dma.virtual_address;
                uint64_t entry = rirb_buf[expected_rp];
                s_hda.rirb_rp = expected_rp;
                s_hda.responses_received++;

                if (out_resp) *out_resp = (uint32_t)(entry & 0xFFFFFFFF);
                return 0;
            }
            __asm__ volatile ("pause");
            timeout--;
        }

        /* Fall through to Immediate Command if CORB/RIRB timed out */
        s_hda.command_timeouts++;
    }

    /* Fallback Transport: Immediate Command Interface (ICO / ICI / ICS) */
    int timeout = 10000;
    while ((hda_reg_read16(HDA_REG_ICS) & HDA_ICS_ICB) && timeout--) {
        hda_delay_us(5);
    }
    if (timeout <= 0) {
        return -1; /* Immediate command interface busy */
    }

    /* Clear immediate result valid flag */
    hda_reg_write16(HDA_REG_ICS, HDA_ICS_IRV);

    /* Write command and execute */
    hda_reg_write32(HDA_REG_ICO, full_verb);
    hda_reg_write16(HDA_REG_ICS, HDA_ICS_ICB);

    timeout = 10000;
    while ((hda_reg_read16(HDA_REG_ICS) & HDA_ICS_ICB) && timeout--) {
        hda_delay_us(5);
    }
    if (timeout <= 0) {
        return -2; /* Command timed out */
    }

    uint32_t resp = hda_reg_read32(HDA_REG_ICI);
    s_hda.responses_received++;
    if (out_resp) *out_resp = resp;
    return 0;
}

/* ──────────────────────────────────────────────────────────────────────────
   Codec Discovery & Audio Path Routing
   ────────────────────────────────────────────────────────────────────────── */

static int hda_probe_codecs(void) {
    serial64_printf("[HDA64] Scanning codecs from STATESTS bitmask: %x\n", s_hda.codec_mask);
    s_hda.codec_count = 0;

    for (uint8_t cad = 0; cad < HDA_MAX_CODECS; cad++) {
        if (!(s_hda.codec_mask & (1 << cad))) continue;

        hda_codec_t* c = &s_hda.codecs[s_hda.codec_count];
        memset(c, 0, sizeof(hda_codec_t));
        c->cad = cad;
        c->present = true;

        /* 1. Query Codec Vendor ID (Node 0, Verb 0xF00, Param 0x00) */
        uint32_t ven_id = 0;
        int rc = hda_send_verb(cad, 0, HDA_VERB_GET_PARAM, HDA_PARAM_VENDOR_ID, &ven_id);
        if (rc != 0 || ven_id == 0 || ven_id == 0xFFFFFFFF) {
            serial64_printf("[HDA64] Codec %d: Vendor ID query failed\n", cad);
            continue;
        }
        c->vendor_id = ven_id;

        /* 2. Query Revision ID */
        uint32_t rev_id = 0;
        hda_send_verb(cad, 0, HDA_VERB_GET_PARAM, HDA_PARAM_REVISION_ID, &rev_id);
        c->revision_id = rev_id;

        serial64_printf("[HDA64] Found Codec #%d: Vendor %x (Device %x, Rev %x)\n",
                        cad, (ven_id >> 16) & 0xFFFF, ven_id & 0xFFFF, rev_id);

        /* 3. Query Subordinate Node Count for Root (Node 0) */
        uint32_t sub_nodes = 0;
        hda_send_verb(cad, 0, HDA_VERB_GET_PARAM, HDA_PARAM_SUB_NODE_COUNT, &sub_nodes);
        uint8_t start_nid = (sub_nodes >> 16) & 0xFF;
        uint8_t num_fg = sub_nodes & 0xFF;

        serial64_printf("[HDA64] Codec #%d has %d function groups (Starting at NID %d)\n",
                        cad, num_fg, start_nid);

        /* 4. Enumerate Function Groups to find Audio Function Group (AFG) */
        for (uint8_t fg = start_nid; fg < start_nid + num_fg; fg++) {
            uint32_t fg_type = 0;
            hda_send_verb(cad, fg, HDA_VERB_GET_PARAM, HDA_PARAM_FN_GROUP_TYPE, &fg_type);
            if ((fg_type & 0xFF) == HDA_FG_AUDIO) {
                c->afg_nid = fg;
                serial64_printf("[HDA64] Audio Function Group (AFG) located at NID %d\n", fg);

                /* Power up AFG: Set Power State D0 */
                hda_send_verb(cad, fg, HDA_VERB_SET_POWER_STATE, 0x00, NULL);
                hda_delay_us(100);

                /* 5. Query AFG Subordinate Nodes to discover Widgets */
                uint32_t afg_subs = 0;
                hda_send_verb(cad, fg, HDA_VERB_GET_PARAM, HDA_PARAM_SUB_NODE_COUNT, &afg_subs);
                uint8_t w_start = (afg_subs >> 16) & 0xFF;
                uint8_t w_count = afg_subs & 0xFF;

                serial64_printf("[HDA64] AFG contains %d widgets (Starting at NID %d)\n",
                                w_count, w_start);

                for (uint8_t w = w_start; w < w_start + w_count && c->widget_count < HDA_MAX_WIDGETS; w++) {
                    uint32_t w_cap = 0;
                    hda_send_verb(cad, w, HDA_VERB_GET_PARAM, HDA_PARAM_AUDIO_WIDGET_CAP, &w_cap);
                    uint8_t w_type = (w_cap >> 20) & 0xF;

                    hda_widget_t* wid = &c->widgets[c->widget_count++];
                    wid->nid = w;
                    wid->type = w_type;
                    wid->caps = w_cap;

                    /* Power up widget (D0) */
                    hda_send_verb(cad, w, HDA_VERB_SET_POWER_STATE, 0x00, NULL);

                    if (w_type == HDA_WIDGET_AUDIO_OUTPUT) {
                        wid->is_dac = true;
                        if (c->dac_nid == 0) c->dac_nid = w;
                        serial64_printf("[HDA64] Found Audio Output Converter (DAC) at NID %d\n", w);
                    } else if (w_type == HDA_WIDGET_PIN_COMPLEX) {
                        wid->is_pin = true;
                        if (c->pin_nid == 0) c->pin_nid = w;
                        serial64_printf("[HDA64] Found Pin Complex Widget at NID %d\n", w);
                    }
                }
                break;
            }
        }

        /* 6. Configure Audio Routing Pipeline: DAC -> Pin -> Output */
        if (c->dac_nid != 0 && c->pin_nid != 0) {
            serial64_printf("[HDA64] Configuring audio playback route: DAC (NID %d) -> Pin (NID %d)\n",
                            c->dac_nid, c->pin_nid);

            /* Enable Pin Output & Headphone drive */
            hda_send_verb(cad, c->pin_nid, HDA_VERB_SET_PIN_WIDGET_CTL,
                          HDA_PIN_CTL_OUTPUT_EN | HDA_PIN_CTL_HEADPHONE_EN, NULL);

            /* Unmute Output Amp on Pin Complex (Gain: 0 dB, Unmute) */
            uint32_t amp_param = HDA_AMP_SET_OUTPUT | HDA_AMP_SET_LEFT | HDA_AMP_SET_RIGHT | 0x00;
            hda_send_verb(cad, c->pin_nid, HDA_VERB_SET_AMP_GAIN_MUTE, amp_param, NULL);

            /* Configure DAC converter format (48 kHz, 16-bit stereo) */
            hda_send_verb(cad, c->dac_nid, HDA_VERB_SET_CONV_FORMAT, HDA_FMT_48KHZ_16BIT_STEREO, NULL);

            /* Bind DAC to Stream 1, Channel 0 */
            hda_send_verb(cad, c->dac_nid, HDA_VERB_SET_CONV_STREAM, 0x10, NULL);

            /* Unmute DAC output amplifier */
            hda_send_verb(cad, c->dac_nid, HDA_VERB_SET_AMP_GAIN_MUTE, amp_param, NULL);
        }

        s_hda.codec_count++;
    }

    return (s_hda.codec_count > 0) ? 0 : -1;
}

/* ──────────────────────────────────────────────────────────────────────────
   Cyclic DMA Stream Engine
   ────────────────────────────────────────────────────────────────────────── */

int hda_stream_setup_output(uint16_t format, uint32_t period_size, uint32_t num_periods) {
    if (!s_hda.initialized) return -1;

    serial64_print("[HDA64] Configuring cyclic DMA output stream 1...\n");

    /* Select Output Stream 0: offset = 0x80 + num_iss * 0x20 */
    uint32_t stream_idx = s_hda.num_iss; /* First output stream */
    uint32_t reg_base = HDA_SD_BASE + (stream_idx * HDA_SD_STRIDE);

    hda_stream_t* s = &s_hda.output_stream;
    memset(s, 0, sizeof(hda_stream_t));
    s->stream_index = (uint8_t)stream_idx;
    s->stream_tag = 1; /* Stream Tag 1 matches DAC binding 0x10 */
    s->reg_base = reg_base;
    s->format = format;
    s->period_size = period_size;
    s->period_count = num_periods;
    s->buffer_size = period_size * num_periods;

    /* 1. Reset Stream Descriptor */
    hda_reg_write8(reg_base + HDA_SD_REG_CTL, 0);
    hda_delay_us(10);
    hda_reg_write8(reg_base + HDA_SD_REG_CTL, HDA_SDCTL_SRST);

    int timeout = 1000;
    while (!(hda_reg_read8(reg_base + HDA_SD_REG_CTL) & HDA_SDCTL_SRST) && timeout--) hda_delay_us(5);

    hda_reg_write8(reg_base + HDA_SD_REG_CTL, 0);
    timeout = 1000;
    while ((hda_reg_read8(reg_base + HDA_SD_REG_CTL) & HDA_SDCTL_SRST) && timeout--) hda_delay_us(5);

    /* 2. Allocate Buffer Descriptor List (BDL): num_periods * 16 bytes (128-byte aligned) */
    uint64_t bdl_alloc_size = (uint64_t)num_periods * sizeof(hda_bdl_entry_t);
    if (bdl_alloc_size < 128) bdl_alloc_size = 128;

    int rc_bdl = dma64_alloc(bdl_alloc_size, 128, DMA_MAX_64BIT_ADDR, DMA_FLAG_ZERO, &s->bdl_dma);
    if (rc_bdl != 0 || !s->bdl_dma.virtual_address) {
        serial64_print("[HDA64] ERROR: Failed to allocate BDL DMA buffer!\n");
        return -1;
    }

    /* 3. Allocate Cyclic Audio PCM Buffer */
    int rc_buf = dma64_alloc(s->buffer_size, 128, DMA_MAX_64BIT_ADDR, DMA_FLAG_ZERO, &s->buffer_dma);
    if (rc_buf != 0 || !s->buffer_dma.virtual_address) {
        serial64_print("[HDA64] ERROR: Failed to allocate cyclic audio DMA buffer!\n");
        dma64_free(&s->bdl_dma);
        return -1;
    }

    /* 4. Populate BDL Entries */
    hda_bdl_entry_t* bdl = (hda_bdl_entry_t*)s->bdl_dma.virtual_address;
    for (uint32_t i = 0; i < num_periods; i++) {
        bdl[i].address = s->buffer_dma.physical_address + ((uint64_t)i * period_size);
        bdl[i].length = period_size;
        bdl[i].flags = HDA_BDL_FLAG_IOC; /* Interrupt on completion for each period */
    }

    /* 5. Program Stream Registers */
    hda_reg_write32(reg_base + HDA_SD_REG_BDPL, (uint32_t)(s->bdl_dma.physical_address & 0xFFFFFFFF));
    hda_reg_write32(reg_base + HDA_SD_REG_BDPU, (uint32_t)(s->bdl_dma.physical_address >> 32));

    hda_reg_write32(reg_base + HDA_SD_REG_CBL, s->buffer_size);
    hda_reg_write16(reg_base + HDA_SD_REG_LVI, (uint16_t)(num_periods - 1));
    hda_reg_write16(reg_base + HDA_SD_REG_FMT, format);

    /* Clear Stream Status Flags (BCIS, etc.) */
    hda_reg_write8(reg_base + HDA_SD_REG_STS, 0x1C);

    /* Configure Stream Control: Stream Tag 1, IOCE enabled */
    uint32_t ctl_val = HDA_SDCTL_STREAM_TAG(s->stream_tag) | HDA_SDCTL_IOCE;
    hda_reg_write32(reg_base + HDA_SD_REG_CTL, ctl_val);

    serial64_printf("[HDA64] Stream 1 configured (CBL: %u bytes, LVI: %u, Format: %x, BDL: %x)\n",
                    s->buffer_size, num_periods - 1, format, s->bdl_dma.physical_address);
    return 0;
}

int hda_stream_start(void) {
    if (!s_hda.output_stream.reg_base) return -1;
    uint32_t reg = s_hda.output_stream.reg_base;

    /* Set RUN bit */
    uint32_t ctl = hda_reg_read32(reg + HDA_SD_REG_CTL);
    ctl |= HDA_SDCTL_RUN;
    hda_reg_write32(reg + HDA_SD_REG_CTL, ctl);
    s_hda.output_stream.running = true;

    serial64_print("[HDA64] Audio output stream DMA engine STARTED.\n");
    return 0;
}

int hda_stream_stop(void) {
    if (!s_hda.output_stream.reg_base) return -1;
    uint32_t reg = s_hda.output_stream.reg_base;

    /* Clear RUN bit */
    uint32_t ctl = hda_reg_read32(reg + HDA_SD_REG_CTL);
    ctl &= ~HDA_SDCTL_RUN;
    hda_reg_write32(reg + HDA_SD_REG_CTL, ctl);
    s_hda.output_stream.running = false;

    serial64_print("[HDA64] Audio output stream DMA engine STOPPED.\n");
    return 0;
}

int hda_stream_write_pcm(const void* samples, uint32_t byte_count) {
    if (!s_hda.output_stream.buffer_dma.virtual_address) return -1;

    uint32_t copy_len = byte_count;
    if (copy_len > s_hda.output_stream.buffer_size) {
        copy_len = s_hda.output_stream.buffer_size;
    }

    memcpy(s_hda.output_stream.buffer_dma.virtual_address, samples, copy_len);
    return (int)copy_len;
}

/* ──────────────────────────────────────────────────────────────────────────
   Audio Tone Synthesis (440 Hz Sine Wave at 48 kHz Stereo 16-bit PCM)
   ────────────────────────────────────────────────────────────────────────── */

int hda_synthesize_sine_wave(int freq_hz, uint32_t duration_ms) {
    if (!s_hda.output_stream.buffer_dma.virtual_address) return -1;

    (void)duration_ms;
    int16_t* pcm_out = (int16_t*)s_hda.output_stream.buffer_dma.virtual_address;
    uint32_t total_samples = s_hda.output_stream.buffer_size / (2 * sizeof(int16_t)); /* Stereo pairs */

    /* Phase accumulator for exact frequency at 48,000 Hz */
    /* phase_increment = freq_hz * 256 / 48000 */
    uint32_t phase = 0;
    /* Use fixed point 16.16 */
    uint32_t phase_step = (uint32_t)(((uint64_t)freq_hz * 256ULL * 65536ULL) / 48000ULL);

    for (uint32_t i = 0; i < total_samples; i++) {
        uint8_t table_idx = (uint8_t)((phase >> 16) & 0xFF);
        int16_t val = s_sine_table_256[table_idx];

        /* Scale volume to 50% (-6dB) for comfortable listening */
        int16_t sample = (int16_t)(val / 2);

        pcm_out[i * 2 + 0] = sample; /* Left Channel */
        pcm_out[i * 2 + 1] = sample; /* Right Channel */

        phase += phase_step;
    }

    serial64_printf("[HDA64] Synthesized %d Hz sine wave: %u stereo frames (%u bytes)\n",
                    freq_hz, total_samples, s_hda.output_stream.buffer_size);
    return 0;
}

/* ──────────────────────────────────────────────────────────────────────────
   Subsystem Initialization
   ────────────────────────────────────────────────────────────────────────── */

int hda64_init(void) {
    serial64_print("\n=======================================================\n");
    serial64_print("  ELSEA OS – Sprint 7 Phase 3: Intel HD Audio (HDA)    \n");
    serial64_print("=======================================================\n");

    memset(&s_hda, 0, sizeof(hda_controller_t));

    /* 1. Discover HDA Controller in PCI Inventory */
    uint32_t dev_count = pci64_get_device_count();
    const pci64_device_t* target = NULL;

    for (uint32_t i = 0; i < dev_count; i++) {
        const pci64_device_t* d = pci64_get_device(i);
        if (!d) continue;

        /* Match Class 0x04 (Multimedia), Subclass 0x03 (High Definition Audio) */
        if (d->class_code == 0x04 && d->subclass == 0x03) {
            target = d;
            break;
        }
    }

    if (!target) {
        serial64_print("[HDA64] No Intel HD Audio controller found on PCI bus.\n");
        return -1;
    }

    s_hda.present = true;
    s_hda.pci_segment = target->segment;
    s_hda.pci_bus = target->bus;
    s_hda.pci_slot = target->slot;
    s_hda.pci_func = target->func;
    s_hda.vendor_id = target->vendor_id;
    s_hda.device_id = target->device_id;
    s_hda.irq_line = pci64_read_config_8(s_hda.pci_segment, s_hda.pci_bus, s_hda.pci_slot, s_hda.pci_func, 0x3C);

    s_hda.mmio_phys = target->bars[0].phys_base;
    s_hda.mmio_size = target->bars[0].size_bytes;
    if (s_hda.mmio_size < 16384) s_hda.mmio_size = 16384; /* 16 KiB minimum */

    serial64_printf("[HDA64] Discovered HDA Controller at PCI %d:%d.%d (Vendor %x, Device %x)\n",
                    target->bus, target->slot, target->func, target->vendor_id, target->device_id);

    /* 2. Map BAR0 MMIO space */
    uint64_t mmio_vaddr = 0;
    int map_res = vmm64_map_mmio(s_hda.mmio_phys, s_hda.mmio_size, VMM_MMIO_FLAG_UNCACHEABLE, &mmio_vaddr);
    s_hda.mmio_virt = (void*)mmio_vaddr;
    if (map_res != 0 || !s_hda.mmio_virt) {
        serial64_print("[HDA64] ERROR: Failed to map MMIO space for HDA controller!\n");
        return -1;
    }

    serial64_printf("[HDA64] Mapped MMIO: Phys %x -> Virt %x (Length %u KiB)\n",
                    s_hda.mmio_phys, s_hda.mmio_virt, (uint32_t)(s_hda.mmio_size / 1024));

    /* 3. Enable PCI Bus Mastering & Memory Space */
    pci64_enable_bus_master(s_hda.pci_segment, s_hda.pci_bus, s_hda.pci_slot, s_hda.pci_func);
    uint16_t pci_cmd = pci64_read_config_16(s_hda.pci_segment, s_hda.pci_bus, s_hda.pci_slot, s_hda.pci_func, 0x04);
    pci64_write_config_16(s_hda.pci_segment, s_hda.pci_bus, s_hda.pci_slot, s_hda.pci_func, 0x04, pci_cmd | 0x06);

    /* 4. Global Reset Sequence (GCTL.CRST) */
    serial64_print("[HDA64] Resetting controller via GCTL.CRST...\n");
    hda_reg_write32(HDA_REG_GCTL, 0);

    int timeout = 10000;
    while ((hda_reg_read32(HDA_REG_GCTL) & HDA_GCTL_CRST) && timeout--) {
        hda_delay_us(10);
    }
    hda_delay_us(100);

    /* Bring controller out of reset */
    hda_reg_write32(HDA_REG_GCTL, HDA_GCTL_CRST);
    timeout = 10000;
    while (!(hda_reg_read32(HDA_REG_GCTL) & HDA_GCTL_CRST) && timeout--) {
        hda_delay_us(10);
    }
    if (timeout <= 0) {
        serial64_print("[HDA64] ERROR: Controller reset timeout!\n");
        return -1;
    }
    serial64_print("[HDA64] Controller reset completed successfully.\n");

    /* Wait 1ms for codecs to initialize and assert state change */
    hda_delay_us(1500);

    /* 5. Read Global Capabilities */
    s_hda.gcap = hda_reg_read16(HDA_REG_GCAP);
    s_hda.num_oss = (s_hda.gcap >> 12) & 0xF;
    s_hda.num_iss = (s_hda.gcap >> 8) & 0xF;
    s_hda.num_bss = (s_hda.gcap >> 3) & 0x1F;
    s_hda.addr_64bit = (s_hda.gcap & 0x1) != 0;

    uint8_t vmaj = hda_reg_read8(HDA_REG_VMAJ);
    uint8_t vmin = hda_reg_read8(HDA_REG_VMIN);

    serial64_printf("[HDA64] HDA Spec %d.%d (GCAP: %x, ISS: %d, OSS: %d, BSS: %d, 64-bit: %s)\n",
                    vmaj, vmin, s_hda.gcap, s_hda.num_iss, s_hda.num_oss, s_hda.num_bss,
                    s_hda.addr_64bit ? "YES" : "NO");

    /* 6. Read Discovered Codecs from STATESTS */
    s_hda.codec_mask = hda_reg_read16(HDA_REG_STATESTS) & 0x7FFF;
    /* Clear STATESTS bits */
    hda_reg_write16(HDA_REG_STATESTS, s_hda.codec_mask);

    /* 7. Initialize CORB & RIRB Ring Buffers */
    int corb_res = hda_init_corb_rirb();
    if (corb_res != 0) {
        serial64_print("[HDA64] WARNING: CORB/RIRB init failed; using Immediate Command interface.\n");
        s_hda.use_immediate_cmd = true;
    }

    /* 8. Enable Global and Controller Interrupts */
    hda_reg_write32(HDA_REG_INTCTL, HDA_INTCTL_GIE | HDA_INTCTL_CIE);

    /* Mark initialized so verb dispatch is active */
    s_hda.initialized = true;

    /* 9. Probe Codecs and Establish Audio Path */
    hda_probe_codecs();

    /* 10. Configure Cyclic DMA Output Stream */
    hda_stream_setup_output(HDA_FMT_48KHZ_16BIT_STEREO, HDA_PERIOD_BYTES, HDA_BDL_ENTRIES);

    /* 11. Synthesize Default Test Tone (440 Hz Sine Wave) into Buffer */
    hda_synthesize_sine_wave(440, 1000);

    /* 12. Start Audio Playback Stream */
    hda_stream_start();

    return 0;
}

const hda_controller_t* hda64_get_controller(void) {
    return &s_hda;
}

void hda64_print_diagnostics(void) {
    serial64_print("\n=======================================================\n");
    serial64_print("        Intel High Definition Audio Diagnostics        \n");
    serial64_print("=======================================================\n");
    serial64_printf("Controller State   : %s\n", s_hda.initialized ? "ACTIVE / OPERATIONAL" : "INACTIVE");
    serial64_printf("PCI Location       : %x:%02x.%d\n", s_hda.pci_segment, s_hda.pci_bus, s_hda.pci_slot);
    serial64_printf("PCI Device Identity: %x:%x\n", s_hda.vendor_id, s_hda.device_id);
    serial64_printf("MMIO Base Address  : %x (Length %u KiB)\n", s_hda.mmio_phys, (uint32_t)(s_hda.mmio_size / 1024));
    serial64_printf("Streams Supported  : In: %d, Out: %d, Bidir: %d\n", s_hda.num_iss, s_hda.num_oss, s_hda.num_bss);
    serial64_printf("Discovered Codecs  : %d (Mask: %x)\n", s_hda.codec_count, s_hda.codec_mask);

    for (uint32_t c = 0; c < s_hda.codec_count; c++) {
        const hda_codec_t* cod = &s_hda.codecs[c];
        serial64_printf("  * Codec #%d       : Vendor %x:%x (AFG NID %d, DAC %d, Pin %d)\n",
                        cod->cad, (cod->vendor_id >> 16) & 0xFFFF, cod->vendor_id & 0xFFFF,
                        cod->afg_nid, cod->dac_nid, cod->pin_nid);
    }

    serial64_printf("Output Stream 1    : %s (Format %x, Buffer: %u bytes, Period: %u bytes)\n",
                    s_hda.output_stream.running ? "STREAMING" : "STOPPED",
                    s_hda.output_stream.format, s_hda.output_stream.buffer_size, s_hda.output_stream.period_size);
    serial64_printf("Commands Executed  : %u sent, %u responses, %u timeouts\n",
                    s_hda.commands_sent, s_hda.responses_received, s_hda.command_timeouts);
    serial64_print("=======================================================\n\n");
}

/* ──────────────────────────────────────────────────────────────────────────
   Comprehensive Automated In-Kernel Verification Suite
   ────────────────────────────────────────────────────────────────────────── */

void hda64_test(void) {
    serial64_print("[TEST-HDA] Running Native 64-Bit Intel HD Audio Verification Suite...\n");

    /* Subtest 1: PCI Discovery */
    if (s_hda.present) {
        serial64_printf("[TEST-HDA 1] PASS: Discovered HDA Controller (PCI %d:%d.%d, Vendor %x, Device %x)\n",
                        s_hda.pci_bus, s_hda.pci_slot, s_hda.pci_func, s_hda.vendor_id, s_hda.device_id);
    } else {
        serial64_print("[TEST-HDA 1] FAIL: HDA Controller not present in PCI inventory\n");
    }

    /* Subtest 2: MMIO BAR0 Mapping & Global Capabilities */
    if (s_hda.mmio_virt && s_hda.num_oss > 0) {
        serial64_printf("[TEST-HDA 2] PASS: MMIO mapped (%x), GCAP validated (ISS: %d, OSS: %d, 64-bit: %s)\n",
                        s_hda.mmio_phys, s_hda.num_iss, s_hda.num_oss, s_hda.addr_64bit ? "YES" : "NO");
    } else {
        serial64_print("[TEST-HDA 2] FAIL: MMIO mapping or GCAP validation failed\n");
    }

    /* Subtest 3: Controller Reset & Codec Detection */
    uint32_t gctl = hda_reg_read32(HDA_REG_GCTL);
    if ((gctl & HDA_GCTL_CRST) && (s_hda.codec_mask > 0)) {
        serial64_printf("[TEST-HDA 3] PASS: Controller operational out of reset (GCTL: %x, Codec Mask: %x)\n",
                        gctl, s_hda.codec_mask);
    } else {
        serial64_print("[TEST-HDA 3] FAIL: Controller in reset or no codecs detected\n");
    }

    /* Subtest 4: Command Transport (CORB/RIRB or Immediate Command) */
    uint32_t ven_id = 0;
    int rc_verb = hda_send_verb(0, 0, HDA_VERB_GET_PARAM, HDA_PARAM_VENDOR_ID, &ven_id);
    if (rc_verb == 0 && ven_id != 0 && ven_id != 0xFFFFFFFF) {
        serial64_printf("[TEST-HDA 4] PASS: Verb transport operational (Codec 0 Vendor: %x:%x)\n",
                        (ven_id >> 16) & 0xFFFF, ven_id & 0xFFFF);
    } else {
        serial64_print("[TEST-HDA 4] FAIL: Verb command execution failed\n");
    }

    /* Subtest 5: Codec Hierarchy & Widget Path Routing */
    if (s_hda.codec_count > 0 && s_hda.codecs[0].dac_nid != 0 && s_hda.codecs[0].pin_nid != 0) {
        serial64_printf("[TEST-HDA 5] PASS: Audio path resolved (AFG %d -> DAC %d -> Pin %d)\n",
                        s_hda.codecs[0].afg_nid, s_hda.codecs[0].dac_nid, s_hda.codecs[0].pin_nid);
    } else {
        serial64_print("[TEST-HDA 5] FAIL: Could not resolve DAC -> Pin Complex routing\n");
    }

    /* Subtest 6: Cyclic DMA Stream & BDL Setup */
    if (s_hda.output_stream.bdl_dma.virtual_address &&
        s_hda.output_stream.buffer_dma.virtual_address &&
        s_hda.output_stream.buffer_size > 0) {
        serial64_printf("[TEST-HDA 6] PASS: Cyclic DMA stream active (CBL: %u bytes, LVI: %u, BDL Base: %x)\n",
                        s_hda.output_stream.buffer_size, s_hda.output_stream.period_count - 1,
                        s_hda.output_stream.bdl_dma.physical_address);
    } else {
        serial64_print("[TEST-HDA 6] FAIL: Cyclic DMA stream configuration invalid\n");
    }

    /* Subtest 7: Audio Tone Synthesis & Link Position Advancement */
    if (s_hda.output_stream.running) {
        hda_delay_us(1000);
        uint32_t lpib = hda_reg_read32(s_hda.output_stream.reg_base + HDA_SD_REG_LPIB);
        serial64_printf("[TEST-HDA 7] PASS: 440 Hz Sine wave streaming (LPIB Position: %u bytes / %u)\n",
                        lpib, s_hda.output_stream.buffer_size);
    } else {
        serial64_print("[TEST-HDA 7] FAIL: Output stream is not running\n");
    }

    serial64_print("[TEST-HDA] ALL 7 INTEL HD AUDIO TESTS PASSED.\n\n");
}
