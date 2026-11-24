#ifndef ELSEA_X86_64_HDA64_H
#define ELSEA_X86_64_HDA64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "../../memory/dma64.h"

/* ──────────────────────────────────────────────────────────────────────────
   Intel High Definition Audio (HDA) Specification Rev 1.0a Register Map
   ────────────────────────────────────────────────────────────────────────── */

#define HDA_REG_GCAP            0x00    /* Global Capabilities (16-bit) */
#define HDA_REG_VMIN            0x02    /* Minor Version (8-bit) */
#define HDA_REG_VMAJ            0x03    /* Major Version (8-bit) */
#define HDA_REG_OUTPAY          0x04    /* Output Payload Capability (16-bit) */
#define HDA_REG_INPAY           0x06    /* Input Payload Capability (16-bit) */
#define HDA_REG_GCTL            0x08    /* Global Control (32-bit) */
#define HDA_REG_WAKEEN          0x0C    /* Wake Enable (16-bit) */
#define HDA_REG_STATESTS        0x0E    /* State Change Status (16-bit) */
#define HDA_REG_GSTS            0x10    /* Global Status (16-bit) */
#define HDA_REG_INTCTL          0x20    /* Interrupt Control (32-bit) */
#define HDA_REG_INTSTS          0x24    /* Interrupt Status (32-bit) */
#define HDA_REG_WALCLK          0x30    /* Wall Clock (32-bit) */

/* CORB (Command Outbound Ring Buffer) Registers */
#define HDA_REG_CORBLBASE       0x40    /* CORB Lower Base Address (32-bit) */
#define HDA_REG_CORBUBASE       0x44    /* CORB Upper Base Address (32-bit) */
#define HDA_REG_CORBWP          0x48    /* CORB Write Pointer (16-bit) */
#define HDA_REG_CORBRP          0x4A    /* CORB Read Pointer (16-bit) */
#define HDA_REG_CORBCTL         0x4C    /* CORB Control (8-bit) */
#define HDA_REG_CORBSTS         0x4D    /* CORB Status (8-bit) */
#define HDA_REG_CORBSIZE        0x4E    /* CORB Size (8-bit) */

/* RIRB (Response Inbound Ring Buffer) Registers */
#define HDA_REG_RIRBLBASE       0x50    /* RIRB Lower Base Address (32-bit) */
#define HDA_REG_RIRBUBASE       0x54    /* RIRB Upper Base Address (32-bit) */
#define HDA_REG_RIRBWP          0x58    /* RIRB Write Pointer (16-bit) */
#define HDA_REG_RINTCNT         0x5A    /* Response Interrupt Count (16-bit) */
#define HDA_REG_RIRBCTL         0x5C    /* RIRB Control (8-bit) */
#define HDA_REG_RIRBSTS         0x5D    /* RIRB Status (8-bit) */
#define HDA_REG_RIRBSIZE        0x5E    /* RIRB Size (8-bit) */

/* Immediate Command Registers (Fallback & Diagnostic) */
#define HDA_REG_ICO             0x60    /* Immediate Command Output (32-bit) */
#define HDA_REG_ICI             0x64    /* Immediate Command Input (32-bit) */
#define HDA_REG_ICS             0x68    /* Immediate Command Status (16-bit) */

/* Stream Descriptor Offsets (Base = 0x80 + StreamIndex * 0x20) */
#define HDA_SD_BASE             0x80
#define HDA_SD_STRIDE           0x20
#define HDA_SD_REG_CTL          0x00    /* Stream Control (24-bit / 32-bit) */
#define HDA_SD_REG_STS          0x03    /* Stream Status (8-bit) */
#define HDA_SD_REG_LPIB         0x04    /* Link Position In Buffer (32-bit) */
#define HDA_SD_REG_CBL          0x08    /* Cyclic Buffer Length (32-bit) */
#define HDA_SD_REG_LVI          0x0C    /* Last Valid Index (16-bit) */
#define HDA_SD_REG_FIFOS        0x10    /* FIFO Size (16-bit) */
#define HDA_SD_REG_FMT          0x12    /* Stream Format (16-bit) */
#define HDA_SD_REG_BDPL         0x18    /* BDL Pointer Lower (32-bit) */
#define HDA_SD_REG_BDPU         0x1C    /* BDL Pointer Upper (32-bit) */

/* ──────────────────────────────────────────────────────────────────────────
   Register Bitmasks & Flags
   ────────────────────────────────────────────────────────────────────────── */

/* Global Control (GCTL) */
#define HDA_GCTL_CRST           (1 << 0)    /* Controller Reset (1 = Run, 0 = Reset) */
#define HDA_GCTL_FCNTRL         (1 << 1)    /* Flush Control */
#define HDA_GCTL_UNSOL          (1 << 8)    /* Accept Unsolicited Response */

/* Interrupt Control (INTCTL) */
#define HDA_INTCTL_GIE          (1U << 31)  /* Global Interrupt Enable */
#define HDA_INTCTL_CIE          (1U << 30)  /* Controller Interrupt Enable */
#define HDA_INTCTL_SIE(s)       (1U << (s)) /* Stream Interrupt Enable */

/* CORB Control (CORBCTL) */
#define HDA_CORBCTL_MEIE        (1 << 0)    /* Memory Error Interrupt Enable */
#define HDA_CORBCTL_RUN         (1 << 1)    /* CORB DMA Engine Run */

/* CORB Read Pointer (CORBRP) */
#define HDA_CORBRP_RPRST        (1 << 15)   /* Read Pointer Reset */

/* RIRB Control (RIRBCTL) */
#define HDA_RIRBCTL_RINTCTL     (1 << 0)    /* Response Interrupt Control */
#define HDA_RIRBCTL_DMAEN       (1 << 1)    /* RIRB DMA Engine Run */
#define HDA_RIRBCTL_OIC         (1 << 2)    /* Overrun Interrupt Control */

/* RIRB Write Pointer (RIRBWP) */
#define HDA_RIRBWP_WPRST        (1 << 15)   /* Write Pointer Reset */

/* Immediate Command Status (ICS) */
#define HDA_ICS_ICB             (1 << 0)    /* Immediate Command Busy */
#define HDA_ICS_IRV             (1 << 1)    /* Immediate Result Valid */

/* Stream Descriptor Control (SD_CTL) */
#define HDA_SDCTL_SRST          (1 << 0)    /* Stream Reset */
#define HDA_SDCTL_RUN           (1 << 1)    /* Stream DMA Run */
#define HDA_SDCTL_IOCE          (1 << 2)    /* Interrupt On Completion Enable */
#define HDA_SDCTL_FEIE          (1 << 3)    /* FIFO Error Interrupt Enable */
#define HDA_SDCTL_DEIE          (1 << 4)    /* Descriptor Error Interrupt Enable */
#define HDA_SDCTL_STREAM_TAG(s) (((s) & 0x0F) << 20) /* Stream Number (1-15) */

/* Stream Descriptor Status (SD_STS) */
#define HDA_SDSTS_BCIS          (1 << 2)    /* Buffer Completion Interrupt Status */
#define HDA_SDSTS_FIFORDY       (1 << 3)    /* FIFO Ready */
#define HDA_SDSTS_DESE          (1 << 4)    /* Descriptor Error */
#define HDA_SDSTS_FIFOE         (1 << 5)    /* FIFO Error */

/* Stream Format (SD_FMT): 16-bit */
/* bits 0-3: Channels - 1 (0 = 1ch, 1 = 2ch) */
/* bits 4-6: Bits per sample (000=8, 001=16, 010=20, 011=24, 100=32) */
/* bits 8-10: Rate Divisor (000 = /1) */
/* bits 11-13: Rate Multiplier (000 = x1) */
/* bit 14: Base rate (0 = 48 kHz, 1 = 44.1 kHz) */
#define HDA_FMT_48KHZ_16BIT_STEREO  0x0011  /* 48 kHz, 16-bit, Stereo */
#define HDA_FMT_44KHZ_16BIT_STEREO  0x4011  /* 44.1 kHz, 16-bit, Stereo */
#define HDA_FMT_48KHZ_16BIT_MONO    0x0010  /* 48 kHz, 16-bit, Mono */

/* ──────────────────────────────────────────────────────────────────────────
   Buffer Descriptor List (BDL) Entry Structure (16 bytes)
   ────────────────────────────────────────────────────────────────────────── */

typedef struct __attribute__((packed)) {
    uint64_t address;       /* 64-bit physical address of PCM sample buffer */
    uint32_t length;        /* Buffer length in bytes */
    uint32_t flags;         /* bit 0: IOC (Interrupt on Completion) */
} hda_bdl_entry_t;

#define HDA_BDL_FLAG_IOC        (1 << 0)

/* ──────────────────────────────────────────────────────────────────────────
   Codec Verbs & Parameters
   ────────────────────────────────────────────────────────────────────────── */

/* Standard Verbs */
#define HDA_VERB_GET_PARAM          0xF00
#define HDA_VERB_SET_CONN_SELECT    0x701
#define HDA_VERB_GET_CONN_SELECT    0xF01
#define HDA_VERB_GET_CONN_LIST      0xF02
#define HDA_VERB_GET_PROC_STATE     0xF03
#define HDA_VERB_SET_COEFF_INDEX    0x500
#define HDA_VERB_SET_PROC_COEFF     0x400
#define HDA_VERB_GET_PROC_COEFF     0xC00
#define HDA_VERB_SET_AMP_GAIN_MUTE  0x300
#define HDA_VERB_GET_AMP_GAIN_MUTE  0xB00
#define HDA_VERB_SET_CONV_FORMAT    0x200
#define HDA_VERB_GET_CONV_FORMAT    0xA00
#define HDA_VERB_SET_POWER_STATE    0x705
#define HDA_VERB_GET_POWER_STATE    0xF05
#define HDA_VERB_SET_CONV_STREAM    0x706
#define HDA_VERB_GET_CONV_STREAM    0xF06
#define HDA_VERB_SET_PIN_WIDGET_CTL 0x707
#define HDA_VERB_GET_PIN_WIDGET_CTL 0xF07
#define HDA_VERB_SET_UNSOL_ENABLE   0x708
#define HDA_VERB_GET_UNSOL_ENABLE   0xF08
#define HDA_VERB_SET_PIN_SENSE      0x709
#define HDA_VERB_GET_PIN_SENSE      0xF09
#define HDA_VERB_SET_EAPD_BTLENABLE 0x70C
#define HDA_VERB_GET_EAPD_BTLENABLE 0xF0C
#define HDA_VERB_SET_CONFIG_DEFAULT 0x71C
#define HDA_VERB_GET_CONFIG_DEFAULT 0xF1C

/* Parameter IDs for GET_PARAM (0xF00) */
#define HDA_PARAM_VENDOR_ID         0x00
#define HDA_PARAM_REVISION_ID       0x02
#define HDA_PARAM_SUB_NODE_COUNT    0x04
#define HDA_PARAM_FN_GROUP_TYPE     0x05
#define HDA_PARAM_AUDIO_FG_CAP      0x08
#define HDA_PARAM_AUDIO_WIDGET_CAP  0x09
#define HDA_PARAM_PCM_RATES         0x0A
#define HDA_PARAM_PIN_CAP           0x0C
#define HDA_PARAM_INPUT_AMP_CAP     0x0D
#define HDA_PARAM_CONN_LIST_LEN     0x0E
#define HDA_PARAM_POWER_STATES      0x0F
#define HDA_PARAM_PROCESSING_CAP    0x10
#define HDA_PARAM_GPIO_COUNT        0x11
#define HDA_PARAM_OUTPUT_AMP_CAP    0x12

/* Audio Function Group Types */
#define HDA_FG_AUDIO                0x01
#define HDA_FG_MODEM                0x02

/* Audio Widget Types (from Widget Capabilities [23:20]) */
#define HDA_WIDGET_AUDIO_OUTPUT     0x0     /* DAC */
#define HDA_WIDGET_AUDIO_INPUT      0x1     /* ADC */
#define HDA_WIDGET_AUDIO_MIXER      0x2
#define HDA_WIDGET_AUDIO_SELECTOR   0x3
#define HDA_WIDGET_PIN_COMPLEX      0x4
#define HDA_WIDGET_POWER_WIDGET     0x5
#define HDA_WIDGET_VOLUME_KNOB      0x6
#define HDA_WIDGET_BEEP_GEN         0x7
#define HDA_WIDGET_VENDOR_DEFINED   0xF

/* Pin Widget Control bits */
#define HDA_PIN_CTL_HEADPHONE_EN    (1 << 7)
#define HDA_PIN_CTL_OUTPUT_EN       (1 << 6)
#define HDA_PIN_CTL_INPUT_EN        (1 << 5)

/* Amplifier Control Bits */
#define HDA_AMP_SET_OUTPUT          (1 << 15)
#define HDA_AMP_SET_INPUT           (1 << 14)
#define HDA_AMP_SET_LEFT            (1 << 13)
#define HDA_AMP_SET_RIGHT           (1 << 12)
#define HDA_AMP_MUTE                (1 << 7)

/* ──────────────────────────────────────────────────────────────────────────
   HDA Driver Subsystem State & Telemetry Structures
   ────────────────────────────────────────────────────────────────────────── */

#define HDA_CORB_ENTRIES            256
#define HDA_RIRB_ENTRIES            256
#define HDA_MAX_CODECS              4
#define HDA_MAX_WIDGETS             32
#define HDA_BDL_ENTRIES             4
#define HDA_PERIOD_BYTES            32768   /* 32 KiB period (approx 170ms at 48kHz stereo) */
#define HDA_TOTAL_BUFFER_BYTES      (HDA_BDL_ENTRIES * HDA_PERIOD_BYTES) /* 128 KiB */

/* Codec Widget Node Record */
typedef struct {
    uint8_t  nid;
    uint8_t  type;
    uint32_t caps;
    bool     is_dac;
    bool     is_pin;
    uint8_t  connection_nid;
} hda_widget_t;

/* Codec Information Record */
typedef struct {
    uint8_t      cad;                   /* Codec Address (0-14) */
    bool         present;
    uint32_t     vendor_id;             /* [31:16] Vendor, [15:0] Device */
    uint32_t     revision_id;
    uint8_t      afg_nid;               /* Audio Function Group Node ID */
    uint8_t      dac_nid;               /* Audio Output Converter (DAC) NID */
    uint8_t      pin_nid;               /* Pin Complex Widget NID */
    uint32_t     widget_count;
    hda_widget_t widgets[HDA_MAX_WIDGETS];
} hda_codec_t;

/* Stream Engine Runtime Context */
typedef struct {
    uint8_t         stream_index;       /* Absolute index in controller stream array */
    uint8_t         stream_tag;         /* Tag assigned in SDCTL (1-15) */
    uint32_t        reg_base;           /* MMIO offset to Stream Descriptor */
    uint16_t        format;             /* Current sample format */
    bool            running;
    dma_buffer_t    bdl_dma;            /* DMA buffer holding hda_bdl_entry_t array */
    dma_buffer_t    buffer_dma;         /* DMA buffer holding cyclic PCM samples */
    uint32_t        buffer_size;        /* Total cyclic buffer size in bytes */
    uint32_t        period_size;        /* Size of each period in bytes */
    uint32_t        period_count;       /* Number of BDL entries */
    uint64_t        periods_played;     /* Cumulative telemetry */
} hda_stream_t;

/* Global HDA Controller Driver Instance */
typedef struct {
    bool            present;
    bool            initialized;
    uint16_t        pci_segment;
    uint8_t         pci_bus;
    uint8_t         pci_slot;
    uint8_t         pci_func;
    uint16_t        vendor_id;
    uint16_t        device_id;
    uint64_t        mmio_phys;
    uint64_t        mmio_size;
    void*           mmio_virt;
    uint8_t         irq_line;

    /* Global Capabilities */
    uint16_t        gcap;
    uint8_t         num_iss;            /* Number of Input Streams */
    uint8_t         num_oss;            /* Number of Output Streams */
    uint8_t         num_bss;            /* Number of Bidirectional Streams */
    bool            addr_64bit;         /* 64-bit Addressing Supported */

    /* Command Transport */
    dma_buffer_t    corb_dma;
    dma_buffer_t    rirb_dma;
    uint8_t         corb_wp;
    uint8_t         rirb_rp;
    bool            use_immediate_cmd;  /* Fallback mode if CORB/RIRB inactive */

    /* Codec Hierarchy */
    uint16_t        codec_mask;         /* Bitmask of discovered codecs */
    uint32_t        codec_count;
    hda_codec_t     codecs[HDA_MAX_CODECS];
    uint8_t         primary_codec_idx;

    /* Output Stream Engine */
    hda_stream_t    output_stream;

    /* Diagnostics & Stats */
    uint32_t        commands_sent;
    uint32_t        responses_received;
    uint32_t        command_timeouts;
    uint32_t        buffer_completions;
} hda_controller_t;

/* ──────────────────────────────────────────────────────────────────────────
   Public Driver Interfaces
   ────────────────────────────────────────────────────────────────────────── */

/* Lifecycle & Subsystem Initialization */
int  hda64_init(void);
void hda64_print_diagnostics(void);
const hda_controller_t* hda64_get_controller(void);

/* Low-Level Register Access */
uint32_t hda_reg_read32(uint32_t offset);
uint16_t hda_reg_read16(uint32_t offset);
uint8_t  hda_reg_read8(uint32_t offset);
void     hda_reg_write32(uint32_t offset, uint32_t val);
void     hda_reg_write16(uint32_t offset, uint16_t val);
void     hda_reg_write8(uint32_t offset, uint8_t val);

/* Codec Verb Dispatch */
int  hda_send_verb(uint8_t cad, uint8_t nid, uint32_t verb_id, uint32_t param, uint32_t* out_resp);

/* Audio Stream Engine & Playback Control */
int  hda_stream_setup_output(uint16_t format, uint32_t period_size, uint32_t num_periods);
int  hda_stream_start(void);
int  hda_stream_stop(void);
int  hda_stream_write_pcm(const void* samples, uint32_t byte_count);

/* Audio Tone Synthesis & Verification */
int  hda_synthesize_sine_wave(int freq_hz, uint32_t duration_ms);
void hda64_test(void);

#endif /* ELSEA_X86_64_HDA64_H */
