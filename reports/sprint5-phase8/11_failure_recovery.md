# ELSEA OS Sprint 5 Phase 8: Failure Recovery & Defensive Hardening

## 1. Overview
The storage manager integrates multi-layer fault tolerance to prevent kernel panics, system hangs, or memory leaks during storage failures.

## 2. Hardened Failure Scenarios
1. **Controller Absence**: If an NVMe or AHCI controller is not installed or detected on PCI, the manager marks its state `NOT FOUND`, skips registration, and continues normal boot without error.
2. **Controller Init Failure**: If HBA reset or NVMe controller enable (`CSTS.RDY`) times out, the controller transitions to `FAILED`. Pre-existing devices remain functional.
3. **Corrupted Partition Tables**: If GPT header or entry array CRC fails, or MBR signature is missing, the disk is treated as raw/unsupported. The manager bypasses the disk and retains the initrd environment.
4. **Invalid Filesystem Superblock**: If `s_magic != 0xEF53` or geometry is corrupted (e.g. block size > 64 KiB), the partition is rejected without mounting.
5. **Missing Root Filesystem**: If all partitions lack verified root hierarchies, the system triggers `recovery64_init(true, "No verified persistent root")`, preserving initrd at `/` with an emergency shell.
6. **I/O Timeout & Degradation**: Bounded polling ensures un responsive drives do not deadlock the kernel. Devices transition from `READY` to `DEGRADED` to `FAILED` based on bounded error counters.
7. **Zero Writes**: Physical disk writes strictly rejected across all backends with `BLOCK_ERR_READONLY (-5)`.
