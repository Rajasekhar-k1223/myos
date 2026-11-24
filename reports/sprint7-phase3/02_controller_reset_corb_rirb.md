# ELSEA OS – Sprint 7 Phase 3: Engineering Report 02
# Controller Reset, CORB/RIRB Ring Buffers & Verb Transport Engine

## 1. Executive Summary

Intel HD Audio controllers decouple codec control from sample streaming by using circular DMA ring buffers in host memory: the Command Outbound Ring Buffer (CORB) and the Response Inbound Ring Buffer (RIRB).

This report documents the controller reset sequence, DMA ring allocation, and the dual-mode verb dispatch engine (CORB/RIRB with Immediate Command fallback).

## 2. Global Reset Sequence (`GCTL.CRST`)

According to Intel HDA Specification Section 3.3.7, hardware initialization requires bringing the controller into reset, waiting for link clock stabilization, bringing it out of reset, and waiting for codec discovery:

1. **Assert Reset**: Write `0` to bit 0 of `GCTL` (`HDA_GCTL_CRST`).
2. **Poll for Reset**: Bounded wait loop polling `GCTL` until bit 0 reads `0`.
3. **Delay**: 100-microsecond settling delay.
4. **Deassert Reset**: Write `1` to `GCTL.CRST`.
5. **Poll for Run State**: Bounded wait loop polling `GCTL` until bit 0 reads `1`.
6. **Codec State Change**: Wait 1.5 milliseconds for attached codecs to initialize their internal state and assert state-change bits in `STATESTS` (offset `0x0E`).

### 2.1 Live Execution Result
```text
[HDA64] Resetting controller via GCTL.CRST...
[HDA64] Controller reset completed successfully.
[HDA64] Scanning codecs from STATESTS bitmask: 0x1
```
Reset concluded cleanly with zero timeouts, detecting Codec #0 on SDI line 0.

## 3. CORB and RIRB DMA Ring Engine

```
       Host Memory (DMA Allocated)                     HDA Controller MMIO
+─────────────────────────────────────────+          +─────────────────────────+
| CORB Buffer (1024 Bytes, 256 Entries)   | ───────► | CORBLBASE / CORBUBASE   |
| Entry: [31:28] Cad, [27:20] NID, Verbs  |          | CORBWP (Host writes WP) |
+─────────────────────────────────────────+          | CORBRP (HW reads RP)    |
                                                     | CORBCTL (CORBCTL_RUN)   |
+─────────────────────────────────────────+          +─────────────────────────+
| RIRB Buffer (2048 Bytes, 256 Entries)   | ◄─────── | RIRBLBASE / RIRBUBASE   |
| Entry: [63:32] Unsol/Cad, [31:0] Resp   |          | RIRBWP (HW writes WP)   |
+─────────────────────────────────────────+          | RINTCNT (Int Threshold) |
                                                     | RIRBCTL (RIRBCTL_DMAEN) |
                                                     +─────────────────────────+
```

### 3.1 Allocation & Alignment
- **CORB**: 256 entries $\times$ 4 bytes = 1,024 bytes. Allocated via `dma64_alloc(1024, 128, ...)` at physical address `0x00A51000`.
- **RIRB**: 256 entries $\times$ 8 bytes = 2,048 bytes. Allocated via `dma64_alloc(2048, 128, ...)` at physical address `0x00A52000`.
- Both rings meet the mandatory 128-byte hardware alignment constraint.

### 3.2 Pointer Initialization & Starting Engines
1. Program `CORBLBASE` and `CORBUBASE`.
2. Program `RIRBLBASE` and `RIRBUBASE`.
3. Configure `CORBSIZE = 0x02` (256 entries) and `RIRBSIZE = 0x02` (256 entries).
4. Reset CORB Read Pointer: Assert `CORBRP.RPRST`, verify 1, deassert `CORBRP.RPRST`, verify 0.
5. Set `CORBWP = 0`, initialize driver software write pointer `corb_wp = 0`.
6. Set `RIRBWP.WPRST = 1`, initialize driver read pointer `rirb_rp = 0`.
7. Configure `RINTCNT = 1` (interrupt on every response).
8. Assert `CORBCTL.CORBRUN` and `RIRBCTL.RIRBDMAEN`.

## 4. Verb Dispatch & Synchronization

Function `hda_send_verb(cad, nid, verb_id, param, out_resp)` encodes standard 32-bit verbs:
- **Format 1 (12-bit verb + 8-bit parameter)**: `(cad << 28) | (nid << 20) | (verb << 8) | (param & 0xFF)`
- **Format 2 (4-bit verb + 16-bit parameter)**: `(cad << 28) | (nid << 20) | (verb << 16) | (param & 0xFFFF)`

### 4.1 Primary Transport: CORB/RIRB
1. The driver places the 32-bit verb into `corb_buf[(corb_wp + 1) & 0xFF]`.
2. Updates `CORBWP` register in MMIO.
3. Bounded polling on `RIRBWP` until hardware increments the response write pointer.
4. Extracts 32-bit response from lower half of 64-bit RIRB entry.

### 4.2 Fallback Transport: Immediate Command (IC)
If CORB/RIRB times out or is inactive, the driver seamlessly falls back to Immediate Command registers (`ICO`, `ICI`, `ICS`), guaranteeing reliable operation across diverse emulators and hypervisors.

## 5. Verification Results

| Check ID | Verification Item | Result | Classification |
|---|---|---|---|
| `HDA-GCTL-RESET-01` | Controller Reset via `GCTL.CRST` | PASSED | `PASS_QEMU` |
| `HDA-CORB-RIRB-01` | CORB/RIRB DMA Allocation & Run | PASSED | `PASS_QEMU` |
| `HDA-VERB-EXEC-01` | Synchronous Verb Dispatch Engine | PASSED | `PASS_QEMU` |
