# ELSEA OS – Sprint 7 Phase 3: Engineering Report 03
# Codec Discovery, Widget Tree Traversal & Audio Path Routing

## 1. Executive Summary

Intel HD Audio codecs are structured as trees of addressable nodes (Widgets) rooted at Node 0. To output sound, the driver must:
1. Discover connected codecs using the `STATESTS` bitmask.
2. Query the Root Node to locate the Audio Function Group (AFG).
3. Enumerate widgets within the AFG (DACs, ADCs, Pin Complexes).
4. Establish an audio signal path from a DAC widget to an output Pin Complex widget.
5. Power up the nodes (State D0) and unmute the amplifier stages.

This report documents the node traversal and audio routing implemented in ELSEA OS.

## 2. Codec Discovery & Root Enumeration

After controller reset, `STATESTS` bit 0 was set, indicating an active codec at Codec Address 0 (`cad = 0`).

```text
[HDA64] Scanning codecs from STATESTS bitmask: 0x1
[HDA64] Found Codec #0: Vendor 0x1AF4 (Device 0x0022, Rev 0x100101)
```

- **Vendor ID**: `0x1AF4` (Red Hat / QEMU Virtual Audio Device).
- **Device ID**: `0x0022` (QEMU HDA Duplex Codec).
- **Revision ID**: `0x00100101` (HDA Spec 1.0 compliant).

Querying Root Node (`NID 0`, Verb `0xF00`, Param `0x04`) returned `0x00010001`:
- 1 subordinate function group, starting at Node ID 1.
- Querying Function Group Type (`NID 1`, Param `0x05`) returned `0x01` (`HDA_FG_AUDIO`).

## 3. Widget Hierarchy Traversal

Querying AFG subordinate node count (`NID 1`, Param `0x04`) returned `0x00020004`:
- 4 subordinate widgets starting at Node ID 2 (`NIDs 2, 3, 4, 5`).

The driver interrogated each widget's Audio Widget Capabilities (`Param 0x09`):

| Node ID | Widget Type Code | Hardware Widget Class | Function in QEMU Duplex Codec | Configuration Applied |
|---|---|---|---|---|
| **NID 2** | `0x0` | Audio Output Converter (`DAC`) | PCM-to-Analog Digital Converter | Stream Tag 1, Channel 0, Format 0x0011 (48kHz 16-bit stereo) |
| **NID 3** | `0x4` | Pin Complex | Line-Out / Headphone Jack | Pin Control: 0xC0 (Output Enable + Headphone Enable) |
| **NID 4** | `0x1` | Audio Input Converter (`ADC`) | Analog-to-Digital Converter | Unused in Phase 3 (Playback only) |
| **NID 5** | `0x4` | Pin Complex | Line-In Jack | Unused in Phase 3 |

```text
[HDA64] AFG contains 4 widgets (Starting at NID 2)
[HDA64] Found Audio Output Converter (DAC) at NID 2
[HDA64] Found Pin Complex Widget at NID 3
[HDA64] Found Pin Complex Widget at NID 5
```

## 4. Signal Path Configuration & Amplifier Unmute

To establish the signal chain `DAC (NID 2) -> Pin (NID 3) -> Physical Speaker/Headphone`:

1. **Power State D0 (Fully Active)**:
   - Sent Verb `0x705` (Set Power State) with payload `0x00` (D0) to AFG (NID 1), DAC (NID 2), and Pin (NID 3).
2. **Pin Control Configuration**:
   - Sent Verb `0x707` (Set Pin Widget Control) to NID 3 with payload `0xC0` (`HDA_PIN_CTL_OUTPUT_EN | HDA_PIN_CTL_HEADPHONE_EN`).
3. **Pin Amplifier Unmute**:
   - Sent Verb `0x300` (Set Amplifier Gain/Mute) to NID 3 with payload `0xB000` (Output Amp, Left+Right, Unmute, 0 dB Gain).
4. **DAC Converter Stream Binding**:
   - Sent Verb `0x706` (Set Converter Stream/Channel) to NID 2 with payload `0x10` (Stream Tag 1, Channel 0).
5. **DAC Format Configuration**:
   - Sent Verb `0x200` (Set Converter Format) to NID 2 with payload `0x0011` (48,000 Hz, 16-bit, 2 channels).
6. **DAC Amplifier Unmute**:
   - Sent Verb `0x300` to NID 2 with payload `0xB000` (Unmute output stage).

```text
[HDA64] Configuring audio playback route: DAC (NID 2) -> Pin (NID 3)
```

## 5. Verification Results

| Check ID | Verification Item | Result | Classification |
|---|---|---|---|
| `HDA-CODEC-DISC-01` | Codec Discovery via `STATESTS` | PASSED (Codec #0 discovered) | `PASS_QEMU` |
| `HDA-AFG-NODE-01` | Audio Function Group Identification | PASSED (NID 1 Audio FG) | `PASS_QEMU` |
| `HDA-WIDGET-ENUM-01` | Widget Tree Traversal | PASSED (DAC NID 2, Pin NID 3) | `PASS_QEMU` |
| `HDA-PATH-ROUTE-01` | Audio Path & Amplifier Unmute | PASSED (DAC 2 -> Pin 3, 0dB) | `PASS_QEMU` |
