# ELSEA OS – Sprint 7 Phase 0: Hardware Security & Reliability Assessment

## 1. Physical Entropy & CSPRNG Security Boundary

In Sprint 6 Phase 10, a major security finding was established:
- **CPUID TRNG Feature Detection**: In `src/arch/x86_64/crypto/crypto_prng64.c`, the kernel queries leaf 1 (ECX bit 30) for `RDRAND` and leaf 7 (EBX bit 18) for `RDSEED`. When running under QEMU `-cpu max` or modern physical silicon, true hardware TRNG is utilized.
- **Software Fallback Vulnerability**: When running under default hypervisor CPUs or older processors lacking hardware TRNG instructions, the kernel falls back to cycle counter jitter (`rdtsc`), system timer ticks, and MAC addresses.
- **Security Assessment**: In virtualized or deterministic container environments, cycle counters and timer intervals advance predictably. An off-path attacker who can approximate system startup can compute Initial Sequence Numbers (ISNs) and ephemeral ports.
- **Certification Gate**: **Production Security Readiness remains BLOCKED** until bare-metal hardware validation confirms operational hardware TRNG (`RDSEED`/`RDRAND`).

## 2. DMA Security & IOMMU Absence (Direct Memory Access Vulnerability)

- **Current State**: Direct physical memory addressing for all DMA operations (`src/arch/x86_64/memory/dma64.c`).
- **Threat Model**:
  - Any bus master device (PCIe card, USB controller, or rogue device connected via Thunderbolt / USB-C) can issue DMA requests to arbitrary 64-bit physical memory addresses.
  - An untrusted peripheral can bypass page table protections (`CR3`), read sensitive kernel data structures (such as the 128-bit SipHash key, process page directories, or passwords), or write directly into executable kernel code pages.
- **Mitigation Requirement**: Future sprints must implement Intel VT-d (DMAR) and AMD-Vi (IVRS) IOMMU page table remapping to restrict device DMA exclusively to explicitly granted buffer frames.

## 3. MMIO Bounds & Pointer Validation

- **Kernel Boundary Protection**: In `src/arch/x86_64/memory/vmm64.c`, dynamic MMIO mapping (`vmm64_map_mmio()`) verifies that requested physical regions do not overlap with conventional RAM frames managed by the PMM.
- **User-Space Memory Boundary**: The graphics syscall `gfx64_present()` enforces strict pointer validation:
  - Rejects NULL and low memory (< 2 MB).
  - Rejects kernel space addresses ($\ge \text{0xFFFF800000000000}$).
  - Verifies user page table presence and user-mode permissions via `vmm64_check_user_access()`.
- **Signed Integer & Overflow Protection**: Buffer pitch and dimensions are validated against integer multiplication overflows before memory copying.

## 4. PCI Configuration Access Protection

- **Port I/O Access (Ports 0xCF8 / 0xCFC)**: Protected by CPU privilege levels (Ring 0 execution required; user-space I/O privilege level `IOPL` is set to 0).
- **PCIe ECAM Protection**: Memory-mapped PCIe configuration spaces are mapped exclusively into kernel virtual address space with supervisor-only permissions (`VMM_FLAG_WRITABLE` without `VMM_FLAG_USER`). User-space processes cannot manipulate PCI configuration registers directly.

## 5. Interrupt Storm Mitigation & Resource Cleanup

- **Level-Triggered PCI Interrupts**: The IOAPIC redirection table marks PCI interrupts as Level-Triggered and Active-Low. Drivers must clear device interrupt status registers prior to issuing Local APIC EOI, preventing interrupt lockup loops.
- **Interrupt Moderation**: The e1000 driver programs `RADV` and `TADV` moderation timers to prevent packet reception bursts from overwhelming the CPU.
- **Deferred Bottom-Half Work**: Time-consuming driver work (packet parsing, buffer allocation) is deferred to the bounded bottom-half queue (`deferred_work64.c`), keeping top-half interrupt service routines under 10 microseconds.
- **Process Termination Cleanup**: The kernel tracks all allocated sockets (`socket64_close_all_for_pid()`) and cleans up open file handles upon `sys_exit`, preventing descriptor and memory leaks.

## 6. UEFI Secure Boot Implications

- **Bootloader Integrity**: When UEFI Secure Boot is enabled in physical firmware, `BOOTX64.EFI` must be signed with a key trusted by the firmware (e.g. Microsoft KEK/DB or a custom user PK/KEK).
- **Kernel Image Integrity**: `BOOTX64.EFI` loads `kernel64.bin` and `initrd64.tar` directly from the FAT32 partition. In a production Secure Boot implementation, the bootloader must verify the cryptographic SHA-256 signature of `kernel64.bin` before transferring execution to Long Mode.
