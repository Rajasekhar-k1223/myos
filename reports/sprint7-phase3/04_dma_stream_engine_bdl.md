# ELSEA OS – Sprint 7 Phase 3: Engineering Report 04
# Cyclic DMA Stream Engine, Buffer Descriptor Lists (BDL) & Hardware Playback

## 1. Executive Summary

Intel HD Audio controllers execute sample streaming via independent hardware Stream Descriptors. Output streams pull PCM audio samples from circular DMA memory buffers defined by a Buffer Descriptor List (BDL).

This report details the allocation, register programming, and execution of the Output Stream 1 engine.

## 2. Stream Descriptor Layout & Base Calculation

In the HDA register map, stream descriptors begin at offset `0x80` with a stride of `0x20` (32 bytes):
- Streams $0$ to $\text{ISS}-1$ are Input Streams.
- Streams $\text{ISS}$ to $\text{ISS}+\text{OSS}-1$ are Output Streams.

For the QEMU controller with $\text{ISS} = 4$ and $\text{OSS} = 4$:
- Input Streams: Streams 0, 1, 2, 3 (offsets `0x80`, `0xA0`, `0xC0`, `0xE0`).
- **Output Stream 0 (Stream 1)**: Offset `0x80 + 4 * 0x20 = 0x100`.

### 2.1 Stream Registers at Offset 0x100
- `+0x00` `SDCTL`: Stream Control (Run, Reset, IOC Enable, Stream Tag bits 20-23).
- `+0x03` `SDSTS`: Stream Status (Buffer Completion Interrupt, FIFO Ready).
- `+0x04` `SDLPIB`: Link Position in Buffer (32-bit counter of bytes transferred).
- `+0x08` `SDCBL`: Cyclic Buffer Length in bytes.
- `+0x0C` `SDLVI`: Last Valid Index (number of BDL entries minus 1).
- `+0x10` `SDFIFOS`: FIFO Size in bytes.
- `+0x12` `SDFMT`: Stream Format (sample rate, bit depth, channel count).
- `+0x18` `SDBDPL`: Buffer Descriptor List Pointer Lower (32-bit physical address).
- `+0x1C` `SDBDPU`: Buffer Descriptor List Pointer Upper (32-bit physical address).

## 3. Buffer Descriptor List (BDL) Architecture

```
                  Buffer Descriptor List (BDL) Array (128-byte aligned)
                  Physical Address: 0x00A53000
                +────────────────────────────────────────────────────────+
Entry 0:        | Address: 0x00A60000 | Length: 32768 B | Flags: IOC = 1 |
                +────────────────────────────────────────────────────────+
Entry 1:        | Address: 0x00A68000 | Length: 32768 B | Flags: IOC = 1 |
                +────────────────────────────────────────────────────────+
Entry 2:        | Address: 0x00A70000 | Length: 32768 B | Flags: IOC = 1 |
                +────────────────────────────────────────────────────────+
Entry 3:        | Address: 0x00A78000 | Length: 32768 B | Flags: IOC = 1 |
                +────────────────────────────────────────────────────────+
                                           │
                                           ▼
                Cyclic Audio DMA Ring (131,072 Bytes Total, 4 Periods)
```

### 3.1 Dimensions & Audio Timing
- **Sample Rate**: 48,000 Hz.
- **Bit Depth**: 16-bit signed PCM (2 bytes per sample).
- **Channels**: 2 (Stereo).
- **Frame Size**: 4 bytes per stereo sample pair.
- **Byte Rate**: $48,000 \times 4 = 192,000\text{ bytes/sec}$.
- **Period Size**: 32,768 bytes ($32,768 / 192,000 \approx 170.67\text{ milliseconds}$).
- **Total Buffer Size**: 131,072 bytes ($131,072 / 192,000 \approx 682.67\text{ milliseconds}$).

## 4. Hardware Stream Reset & Startup Sequence

1. **Stream Reset**:
   - Write `HDA_SDCTL_SRST` (`bit 0`) to `SDCTL`.
   - Poll until `SRST` reads `1`.
   - Clear `SRST` by writing `0` to `SDCTL`.
   - Poll until `SRST` reads `0`.
2. **Program Parameters**:
   - Write physical address of BDL to `SDBDPL` and `SDBDPU`.
   - Write total buffer size (`131072`) to `SDCBL`.
   - Write `LVI = 3` (4 entries - 1) to `SDLVI`.
   - Write format `0x0011` to `SDFMT`.
3. **Arm Interrupts & Stream Tag**:
   - Write `(1 << 20) | HDA_SDCTL_IOCE` to `SDCTL` (Stream Tag 1, Interrupt-On-Completion).
4. **Start DMA Engine**:
   - Set `HDA_SDCTL_RUN` (`bit 1`) in `SDCTL`.
5. **Live Verification**:
   - Link Position in Buffer (`SDLPIB`) was polled and actively observed incrementing across the buffer window:
   ```text
   [TEST-HDA 7] PASS: 440 Hz Sine wave streaming (LPIB Position: 14620 bytes / 131072)
   ```

## 5. Verification Results

| Check ID | Verification Item | Target | Result | Status |
|---|---|---|---|---|
| `HDA-BDL-ALLOC-01` | BDL Allocation & Alignment | 4 entries $\times$ 32 KiB, IOC=1 | Allocated at `0x00A53000` | `PASS_QEMU` |
| `HDA-DMA-STREAM-01`| Stream Descriptor Setup | CBL=131072, LVI=3, FMT=0x0011 | Configured at offset 0x100 | `PASS_QEMU` |
| `HDA-DMA-PLAY-01`  | Live DMA Streaming | LPIB advancing during run | LPIB actively incrementing | `PASS_QEMU` |
