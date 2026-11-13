# ELSEA OS – Sprint 7 Phase 0: Native Audio Subsystem Readiness Report

## 1. Audio Architecture Context

In legacy 32-bit Protected Mode (Sprint 3), ELSEA OS implemented sound playback using:
- **SoundBlaster 16 (`sb16.c`)**: ISA I/O ports 0x220, DMA channel 1, 8-bit unsigned PCM at 22,050 Hz mono.
- **AC'97 Prototype (`ac97.c`)**: PCI audio prototype (BAR0 NAM mixer, BAR1 NABM bus master).

However, in **x86-64 UEFI Long Mode**, ISA SoundBlaster 16 does not exist on modern silicon, and AC'97 has been universally superseded by **Intel High Definition Audio (HDA)** (Intel HD Audio Specification Rev 1.0a).

Currently, in the 64-bit kernel (`src/arch/x86_64/`), **ZERO AUDIO IMPLEMENTATION EXISTS**.

## 2. Intel High Definition Audio (HDA) Architecture

Intel HD Audio is the universal audio architecture on modern PC platforms (Intel PCH, AMD FCH, and virtualized hypervisors including QEMU with `-device intel-hda,id=sound0 -device hda-duplex,id=sound-codec0`):

```
+---------------------------------------------------------------------------------+
| Ring 3 User Applications / Desktop Media Player (sys_audio_play, sys_audio_vol) |
+---------------------------------------------------------------------------------+
                                        | System Calls (Syscalls 44–46)
+---------------------------------------------------------------------------------+
| Kernel Audio Service & Software Mixer (audio64.c): Mixing, Ring Buffers, Formats |
+---------------------------------------------------------------------------------+
                                        | PCM Frames (16-bit 44.1kHz / 48kHz Stereo)
+---------------------------------------------------------------------------------+
| Intel HD Audio Controller Driver (hda64.c): MMIO Registers, Stream Engine       |
+---------------------------------------------------------------------------------+
          |                                                       |
+---------------------------------------+       +---------------------------------+
| Command & Response DMA Rings          |       | Buffer Descriptor List (BDL)    |
| - CORB (Command Outbound Ring Buffer) |       | - Circular DMA buffer list      |
| - RIRB (Response Inbound Ring Buffer) |       | - Period interrupt generation   |
+---------------------------------------+       +---------------------------------+
          |                                                       |
+---------------------------------------------------------------------------------+
| Audio Codec Driver (Realtek ALCxxx / Conexant / QEMU Duplex Codec)              |
| - Node Tree Traversal (Root -> Audio Function Group -> DAC / Pin Widget)        |
| - Pin Widget Configuration (EAPD, Output Enable, Jack Detect)                  |
| - Amplifier Gain & Mute Controls                                                |
+---------------------------------------------------------------------------------+
```

## 3. Engineering Requirements for Native Audio

To establish reliable, glitch-free audio playback in 64-bit UEFI Long Mode, seven distinct components must be engineered:

1. **PCI Discovery & MMIO Mapping**:
   - Locate PCI device with Class `0x04` (Multimedia), Subclass `0x03` (High Definition Audio).
   - Map 16 KiB MMIO BAR0 via `vmm64_map_mmio()` as uncacheable device memory.

2. **Controller Reset & Clock Configuration**:
   - Assert Global Control Register (`GCTL`) reset bit, poll for reset completion, bring controller out of reset, and wait for codec discovery bitmask in `STATESTS`.

3. **CORB and RIRB Command Transport**:
   - Allocate physically contiguous DMA memory via `dma64_alloc()`:
     - **CORB**: 256 entries $\times$ 4 bytes = 1,024 bytes (128-byte aligned).
     - **RIRB**: 256 entries $\times$ 8 bytes = 2,048 bytes (128-byte aligned).
   - Write verb commands to codecs and read synchronous responses.

4. **Codec Node Discovery & Path Routing**:
   - Query Root Node (`Node 0`) and locate Audio Function Group (`AFG`, Sub-node `0x01`).
   - Enumerate widgets: Digital-to-Analog Converters (`DAC`), Audio Output, Pin Complexes (Headphone, Speaker, Line-Out).
   - Establish connection path: `DAC (e.g. Node 0x02) -> Pin Widget (e.g. Node 0x03) -> Speaker/Line Out`.
   - Enable Pin Complex output and set Pin Control register to `0x40` (Headphone/Out enable).

5. **DMA Buffer Descriptor List (BDL) & Circular PCM Buffers**:
   - Allocate a BDL array of at least 2 entries (double-buffering / ping-pong buffers).
   - Allocate DMA circular audio buffer (e.g. 64 KiB total, two 32 KiB periods).
   - Configure Output Stream 1 (SD0OUT): set stream format (16-bit, 48,000 Hz, 2 channels), write BDL physical address, set cyclic buffer length, and arm interrupts.

6. **Interrupt Handling & Period Servicing**:
   - Route HDA interrupt via IOAPIC / MSI.
   - On Buffer Completion Interrupt (BCI), advance software write pointers, refill played buffer period, and clear interrupt status in stream status register (`SDSTS`).

7. **System Call & Mixer Interface**:
   - Introduce native 64-bit audio syscalls:
     - `SYS_AUDIO_WRITE`: Stream PCM samples into ring buffer.
     - `SYS_AUDIO_CONTROL`: Get/set master volume, mute, playback status.
     - `SYS_AUDIO_INFO`: Enumerate audio output devices and sample rates.

## 4. Audio Subsystem Readiness Verdict

- **Current State**: **`MISSING (0% implemented in 64-bit mode)`**
- **Feasibility**: High (Intel HDA specification is standardized and supported in all modern x86 platforms and QEMU).
- **Prerequisites**: `dma64.c` (Implemented), `pci64.c` (Implemented), `ioapic64.c` (Implemented), `vmm64.c` (Implemented).
- **Minimum Implementation Path**: Staging HDA controller MMIO + CORB/RIRB verb engine + simple 2-buffer BDL DMA stream + fixed 48 kHz 16-bit stereo playback.
