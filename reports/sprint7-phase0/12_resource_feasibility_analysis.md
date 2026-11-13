# ELSEA OS – Sprint 7 Phase 0: Resource Feasibility Analysis

## 1. Resource Estimation for Candidate Platform Subsystems

This analysis assesses kernel memory, stack, interrupt overhead, and CPU budget for each proposed hardware subsystem in Sprint 7.

| Proposed Subsystem / Driver | Static Kernel BSS Memory | DMA Memory (< 4 GiB) | Kernel Stack Requirement | Interrupt Frequency & Overhead | CPU Utilization (Est.) | Core Dependencies |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **Intel HD Audio (HDA)** | 8 KB (device context, codec widgets, mixers) | 64 KB (CORB 1KB, RIRB 2KB, BDL 1KB, 2x30KB PCM buffers) | 2 KB per call | 100–200 Hz (Buffer Completion Interrupts); < 5 $\mu$s per ISR | < 0.5% (DMA transfers automated in hardware) | `dma64.c`, `pci64.c`, `ioapic64.c`, `vmm64.c` |
| **ACPI S5 Soft-Shutdown** | 2 KB (FADT table pointers, PM1a/b registers) | 0 KB | 1 KB | None (Executed once at system shutdown) | 0.0% | `acpi64.c`, `vmm64.c`, Port I/O |
| **Device Manager (`devmgr64`)**| 32 KB (Static tree nodes, 128 devices max) | 0 KB | 1.5 KB | None (Passive management structure) | < 0.1% | `heap64.c`, `pci64.c`, `string64.c` |
| **SMP Multi-Core Startup** | 64 KB (Per-CPU TSS, IST stacks, GDT entries) | 4 KB (16-bit real-mode trampoline at 0x8000) | 16 KB per core (independent kernel stack) | Inter-Processor Interrupts (IPIs) on demand; < 2 $\mu$s per TLB shootdown | Multi-core scaling (N-fold capacity) | `apic64.c`, `pmm64.c`, `vmm64.c`, `gdt64.c`, `spinlock64.h` |
| **I²C Controller & I²C HID** | 16 KB (I²C bus state, ring queues, HID tables) | 4 KB (I²C DMA / FIFO buffers) | 2 KB per call | 60–120 Hz (Trackpad touch reports); < 8 $\mu$s per ISR | < 0.8% | `pci64.c`, `vmm64.c`, `input64.c`, `hid_parser.c`, GPIO |
| **e1000e PCIe Gigabit NIC** | 12 KB (NIC state, extended filters, MAC) | 256 KB (128-descriptor RX/TX rings, packet buffers) | 2 KB per call | 200–2,000 Hz (Moderated packet interrupts); < 8 $\mu$s per ISR | 1.0–3.0% under network load | `dma64.c`, `pci64.c`, `netif64.c`, `net_buf.c` |
| **Software Framebuffer AVX** | 0 KB | 0 KB | 512 B | None (Synchronous blit) | 2.0–5.0% during desktop redrawing | `gfx64.c`, `cpuid64.c` (AVX2 detection) |

## 2. Kernel Memory Feasibility Assessment

### Current Physical & Heap Budget
- **Physical RAM Detected**: 2047 MB (524,256 pages).
- **Static Kernel Binary**: 278 KB (`kernel64.bin`).
- **Initial RAM Disk**: 1.3 MB (`initrd64.tar`).
- **DMA Allocations (Active)**: ~640 KB allocated for e1000, NVMe, AHCI, and xHCI rings.
- **Kernel Heap**: 32 MB static heap window (`heap64.c`).

### Projected Memory Impact of Candidate Subsystems
- Implementing the Device Manager, Intel HD Audio, and ACPI S5 shutdown requires a combined total of **under 120 KB of RAM** and **64 KB of DMA buffers**.
- Implementing SMP multi-core startup requires **64 KB of stack/TSS memory** and **4 KB for the low-memory trampoline**.
- The existing memory manager (`pmm64.c`) and kernel heap (`heap64.c`) possess overwhelming headroom to support these additions without pressure on user-space applications.

## 3. Infrastructure & Dependency Evaluation

None of the proposed subsystems require external runtime servers, microkernel message daemons, or heavy dependencies:
- Intel HDA runs completely self-contained within kernel space using memory-mapped I/O and circular DMA rings.
- Device Manager operates as an internal kernel registry and tree structure.
- ACPI shutdown and power control interact directly with FADT hardware registers.
- All drivers interface cleanly with existing native primitives (`dma64`, `vmm64`, `pci64`, `ioapic64`).
