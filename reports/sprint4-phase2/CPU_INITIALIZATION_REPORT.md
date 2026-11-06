# ELSEA OS – 64-Bit CPU Initialization Report
**Sprint 4, Phase 2: Native x86-64 Kernel Foundation & UEFI Integration**
**Classification: Kernel Core Subsystem Report**
**File References: `src/arch/x86_64/cpu/gdt64.c`, `cpu64.c`, `cpuid64.c`**
**Status: Certified / Implemented**

---

## 1. Executive Summary

This report documents the initialization of the x86-64 Central Processing Unit in ELSEA OS. Upon receiving control from UEFI Boot Services, the CPU is running in Long Mode under firmware-installed control tables. 

To achieve full operating system autonomy, ELSEA OS installs a native 64-bit Global Descriptor Table (GDT), a 64-bit Task State Segment (TSS) with an Interrupt Stack Table (IST), enables No-Execute (`NX`) page protection, initializes the x87 FPU and SSE vector units, queries CPU capabilities via `CPUID`, and reloads all processor segment registers.

---

## 2. 64-Bit Global Descriptor Table (GDT)

In 64-bit Long Mode, segmentation is mostly disabled: base addresses for `CS`, `DS`, `ES`, and `SS` are forced to 0, and limits are ignored. However, descriptors are still required to define privilege levels, 64-bit code mode (`L=1`), and the Task State Segment.

### GDT64 Descriptors:

| Index | Selector | Type | Name | Attributes | Description |
|---|---|---|---|---|---|
| 0 | `0x00` | 8-byte | Null Descriptor | `0x0000000000000000` | Mandatory CPU null entry |
| 1 | `0x08` | 8-byte | Kernel Code 64 | `0x00AF9A000000FFFF` | Ring 0, Executable, Read, `L=1` (64-bit), `D=0` |
| 2 | `0x10` | 8-byte | Kernel Data 64 | `0x00CF92000000FFFF` | Ring 0, Read/Write, `D/B=1` |
| 3 | `0x18` | 8-byte | User Data 64 | `0x00CFF2000000FFFF` | Ring 3, Read/Write (prepared for Phase 3) |
| 4 | `0x20` | 8-byte | User Code 64 | `0x00AFF8000000FFFF` | Ring 3, Executable, `L=1`, `D=0` |
| 5–6 | `0x28` | 16-byte | 64-bit TSS | Split 16-byte descriptor | Task State Segment pointing to `g_tss64` |

### Far Return Reloading:
The code segment selector cannot be updated with a simple `mov %ax, %cs`. In `gdt64_reload()`, `CS` is loaded via a far return:
```assembly
pushq $0x08
leaq 1f(%rip), %rax
pushq %rax
lretq
1:
mov $0x10, %ax
mov %ax, %ds
mov %ax, %es
mov %ax, %ss
mov %ax, %fs
mov %ax, %gs
```

---

## 3. 64-Bit Task State Segment (TSS) & IST

In x86-64, hardware task switching is removed. The TSS is utilized exclusively for:
1. `RSP0`: The stack pointer loaded when privilege level switches from Ring 3 to Ring 0.
2. `IST1..IST7`: The **Interrupt Stack Table**, allowing designated critical exceptions (such as Double Fault `#DF`) to execute on a dedicated, uncorrupted stack even during total stack exhaustion.

### Configuration in ELSEA OS:
- **TSS Size:** 104 bytes.
- **RSP0 Stack:** Allocated 16 KiB dedicated kernel privilege stack (`g_tss64.rsp0`).
- **IST1 Stack:** Allocated 16 KiB dedicated stack for Double Faults (`g_tss64.ist1`).
- **Activation:** The 16-byte TSS descriptor is loaded into the processor Task Register using `ltr %ax` with selector `0x28`.

---

## 4. Control Registers & Hardware Modes

ELSEA OS configures the CPU control registers for memory protection and vector computation:

### `IA32_EFER` (Extended Feature Enable Register, MSR `0xC0000080`):
- Bit 8 (`LME - Long Mode Enable`): `1`
- Bit 10 (`LMA - Long Mode Active`): `1` (Verified by Test B)
- Bit 11 (`NXE - No-Execute Enable`): `1` (Allows marking data and stack pages as non-executable to prevent exploit payload execution)

### `CR0` (System Control Register):
- Bit 0 (`PE - Protected Mode`): `1`
- Bit 1 (`MP - Monitor Coprocessor`): `1`
- Bit 2 (`EM - Emulation`): `0` (Hardware FPU present)
- Bit 16 (`WP - Write Protect`): `1` (Ring 0 cannot write to read-only user pages)
- Bit 31 (`PG - Paging`): `1`

### `CR4` (Architecture Extensions):
- Bit 5 (`PAE - Physical Address Extension`): `1` (Required for 4-level paging)
- Bit 9 (`OSFXSR - Fast FPU/SSE Save/Restore`): `1` (Enables `FXSAVE`/`FXRSTOR` and 128-bit XMM registers)
- Bit 10 (`OSXMMEXCPT - Unmasked SIMD Exceptions`): `1` (Routes SIMD exceptions to `#XM` / Vector 19)

### x87 FPU & SSE Initialization:
Executed via `fninit` and setting `CR0.MP = 1`, `CR0.EM = 0`, `CR4.OSFXSR = 1`. This allows immediate use of 128-bit SIMD registers (`XMM0..XMM15`) in kernel code and userspace.

---

## 5. CPUID Feature Detection (Test D)

During kernel bootstrap, `cpuid64_detect()` queries CPUID leaves `0x00000000`, `0x00000001`, and `0x80000001`:

```
[TEST-D] Detecting CPU features via CPUID...
[CPU] Vendor: AuthenticAMD, Family: 15, Model: 107, Stepping: 1
[CPU] Features: CMOV FPU SSE SSE2 SSE3   NX LM
[CPU] NX (No-Execute) page protection active in EFER
[CPU] x87 FPU & SSE 128-bit extensions initialized
[TEST-D] PASSED: CPU features validated, FPU & SSE active
```

The processor was verified to support CMOV, x87 FPU, SSE, SSE2, SSE3, NX (No-Execute), and Long Mode (LM).

