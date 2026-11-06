# ELSEA OS – Security Notes (RC-1)

---

## 1. Installation Safety Guarantees

- **Two-Level Modal Authorization**: Step 17 requires explicit user review and interactive checkbox confirmation before generating a cryptographically scoped authorization token.
- **Hardware Fingerprint Revalidation**: Target storage device identity is verified by bus type, capacity, sector size, and device model before any destructive operation.
- **Strict Partition Boundaries**: The EXT2 formatter and payload installers are bound strictly to sectors within Partition 1 (LBA 2048 .. 1048575). Sector 0 is modified only to write GRUB MBR bootstrap code with partition table entries preserved.
- **Production Boot Safety**: Early boot storage diagnostics automatically detect active partition tables and bypass all write operations on installed systems.

---

## 2. Memory Protection

- **Paging Protection**: Kernel code and data are mapped with supervisor privilege.
- **Userspace Syscalls**: Dispatched exclusively through `INT 0x80` with bounded pointer validation.

