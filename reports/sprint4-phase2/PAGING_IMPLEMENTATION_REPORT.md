# ELSEA OS – 64-Bit 4-Level Paging Implementation Report
**Sprint 4, Phase 2: Native x86-64 Kernel Foundation & UEFI Integration**
**Classification: Virtual Memory Architecture Specification**
**File Reference: `src/arch/x86_64/memory/vmm64.c`**
**Status: Certified / Implemented**

---

## 1. Executive Summary

While UEFI firmware configures a preliminary set of page tables to support execution during boot services, the operating system cannot rely on firmware page tables after `ExitBootServices`. Firmware page tables may encompass fragmented identity mappings, lack higher-half mappings, and do not permit dynamic memory expansion.

This report documents the design and deployment of the **ELSEA OS Native 4-Level Paging System (VMM64)**. VMM64 constructs an independent PML4 hierarchy, identity-maps the lower 4 GiB using 2 MiB large pages, maps the GOP linear framebuffer, establishes the higher-half kernel window (`0xFFFFFFFF80000000`), switches `CR3`, and provides dynamic virtual-to-physical translation routines.

---

## 2. 4-Level Paging Architecture

x86-64 long mode utilizes a 4-level paging hierarchy dividing 48-bit virtual addresses into five 9-bit indices and a 12-bit page offset:

```
63        48 47     39 38     30 29     21 20     12 11          0
+-----------+---------+---------+---------+---------+------------+
| Sign Ext. |  PML4   |  PDPT   |   PD    |   PT    |   Offset   |
| (16 bits) | (9 bits)| (9 bits)| (9 bits)| (9 bits)| (12 bits)  |
+-----------+---------+---------+---------+---------+------------+
```

### Canonical Address Spaces:
- **Canonical Lower Half:** `0x0000000000000000` to `0x00007FFFFFFFFFFF` (Userspace processes and early boot buffers).
- **Canonical Upper Half:** `0xFFFF800000000000` to `0xFFFFFFFFFFFFFFFF` (Kernel text, heap, device drivers, and I/O structures).

### Page Table Entry (PTE) Flags:
- Bit 0 (`PRESENT`): Page is resident in physical memory.
- Bit 1 (`WRITABLE`): Read/Write permissions (`1 = RW`, `0 = RO`).
- Bit 2 (`USER`): Privilege level (`1 = Ring 3`, `0 = Ring 0`).
- Bit 3 (`PWT`): Page-level write-through.
- Bit 4 (`PCD`): Cache disable.
- Bit 7 (`PAT` / `PS`): Page Size (`1 = 2 MiB Large Page` in PD, `4 KiB` in PT).
- Bit 63 (`NX`): No-Execute flag (when enabled by `EFER.NXE`).

---

## 3. Initial Mapping & Layout

When `vmm64_init()` executes:

1. **Root PML4 Allocation:** Allocates a dedicated 4 KiB frame from PMM64 at `0x00100000`.
2. **4 GiB Physical Identity Map:**
   - Populates PML4[0] pointing to a Page Directory Pointer Table (PDPT).
   - Allocates 4 Page Directories (PDs) representing 4 GiB of physical address space.
   - Sets the `PS` (Page Size) bit on all 2,048 PD entries, creating 2 MiB identity mappings (`0x00000000` to `0xFFFFFFFF`) with `PRESENT | WRITABLE | HUGE`.
   - This ensures the kernel, early stack, and all physical memory regions remain executable without translation overhead.
3. **Explicit GOP Linear Framebuffer Mapping:**
   - Maps the GOP physical base address (`0x80000000`) and the subsequent 4,000 KiB aperture with `PRESENT | WRITABLE` flags.
4. **Higher-Half Kernel Mapping:**
   - Populates PML4[511] pointing to a dedicated PDPT, mapping virtual addresses `0xFFFFFFFF80000000` to the physical base `0x00000000` (allowing transparent higher-half migration in subsequent phases).

---

## 4. CR3 Transition & Translation Independence

Once the 4-level hierarchy is constructed in RAM, the kernel performs the architectural transition by writing the physical address of the PML4 into `CR3`:

```c
__asm__ volatile ("mov %0, %%cr3" : : "r"(g_vmm.root_pml4) : "memory");
```

This instruction flushes the entire Translation Lookaside Buffer (TLB), abandoning firmware paging structures and placing the CPU under complete control of ELSEA OS page tables.

---

## 5. Dynamic Virtual Memory API

VMM64 exposes functions for dynamic page-table walking, demand allocation, and unmapping:

- `bool vmm64_map_page(uint64_t virt, uint64_t phys, uint64_t flags)`: Traverses the 4-level tree from PML4 -> PDPT -> PD -> PT, automatically allocating intermediate tables from PMM64 if missing, and installs the physical page translation.
- `void vmm64_unmap_page(uint64_t virt)`: Locates the terminal PT entry for `virt`, clears the `PRESENT` bit, and invalidates the CPU TLB entry using `invlpg (%rax)`.
- `uint64_t vmm64_virt_to_phys(uint64_t virt)`: Returns the underlying physical address by walking the active page tables.

---

## 6. Verification & Test Results (Tests G & H)

During the boot validation run, VMM64 passed all tests:

```
[TEST-G] Initializing native 4-level paging (VMM64)...
[VMM] Allocated root PML4 at physical address: 0x0x0000000000100000
[VMM] Identity mapped first 4 GiB physical RAM using 2 MiB huge pages
[VMM] Explicitly mapped GOP linear framebuffer at 0x0x0000000080000000 (4000 KiB)
[VMM] Higher-half kernel space mapped at 0xFFFFFFFF80000000
[VMM] Successfully switched CR3 to native ELSEA OS 4-level page tables!
[TEST-G] Mapped 0x0x0000600000000000 -> 0x0x0000000000108000 (Read/Write OK)
[TEST-G] PASSED: 4-level virtual page mapping and unmapping verified
[TEST-H] Initiating deliberate Page Fault verification test...
[TEST-H] Mapped test page at 0x0x0000700000000000, wrote value: 0x0x123456789ABCDEF0
[TEST-H] Unmapped test page at 0x0x0000700000000000. Preparing to trigger #PF...
[PF-TEST] Caught expected page fault! CR2: 0x0x0000700000000000, Error Code: 0x0x0000000000000000, RIP: 0x0x000000000100293E
[TEST-H] SUCCESS: Page fault correctly caught, handled, and recovered!
```

Virtual page `0x0000600000000000` was dynamically allocated, mapped, verified through memory writes, and safely unmapped. Test H then confirmed that accessing unmapped virtual memory triggers an architectural `#PF` (Vector 14) that is safely caught by the IDT and recovered.

