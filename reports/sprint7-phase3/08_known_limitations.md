# ELSEA OS – Sprint 7 Phase 3: Engineering Report 08
# Known Limitations, Scope Boundaries & Sprint 7 Phase 4 Roadmap

## 1. Scope Boundary Enforcement

Sprint 7 Phase 3 focuses strictly on the **Kernel-Level Intel HD Audio Driver & Cyclic DMA Stream Engine**.

To maintain strict modular isolation and manageable complexity, several higher-level features are explicitly deferred to subsequent phases in accordance with the Sprint 7 platform roadmap:
- **Audio Service & Software Mixer**: Deferred to Sprint 7 Phase 4.
- **Audio System Calls (`SYS_AUDIO_WRITE`, `SYS_AUDIO_CONTROL`)**: Deferred to Sprint 7 Phase 4.
- **Desktop Volume Control & Media Player**: Deferred to Sprint 7 Phase 4.
- **Microphone / Line-In ADC Recording**: Deferred to future revisions (Phase 3 implements output only).

## 2. Documented Architectural Limitations

### 2.1 Multi-Stream & Multi-Channel Constraints
1. **Single Playback Stream**: Phase 3 supports 1 active output stream (Output Stream 1, mapped to SD0OUT). Simultaneous playback from multiple independent processes requires the kernel software mixer scheduled for Phase 4.
2. **Channel Format**: Playback is fixed at standard 48,000 Hz, 16-bit signed stereo PCM. 5.1/7.1 surround sound and non-standard rates (e.g. 96 kHz, 192 kHz) are not currently exposed.

### 2.2 Codec Tree Complexity
1. **Standard Codec Topologies**: The widget traversal algorithm resolves standard topologies (such as QEMU Duplex Codec and Realtek ALC88x/ALC892). Unconventional codecs requiring dynamic coefficient programming (`SET_COEFF_INDEX`) or vendor-specific EAPD initialization are not yet supported.
2. **Dynamic Jack Detection**: Unsolicited response handling for 3.5mm jack insertion/removal is not active; output pins are maintained in forced enable state (`0xC0`).

### 2.3 Physical Hardware Environment
- All testing was performed under QEMU with the standard `intel-hda` and `hda-duplex` devices.
- Bare-metal physical execution is designated `NOT_TESTED_PHYSICAL` to comply with sandbox integrity guidelines.
