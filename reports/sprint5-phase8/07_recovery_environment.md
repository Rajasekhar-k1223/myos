# ELSEA OS Sprint 5 Phase 8: Native Recovery Environment

## 1. Objective and Activation
The recovery subsystem (`src/arch/x86_64/storage/recovery64.c / .h`) provides emergency diagnostic access when persistent root filesystems are corrupted, unavailable, or missing.

## 2. Capabilities
- **Root Preservation**: Preserves TAR initrd as the active root filesystem (`/`).
- **Storage Diagnostics**: Lists discovered PCI controllers, block devices, partition tables, and superblock geometry.
- **Strict Non-Destructive Operation**: Never runs automatic destructive repair, format, or write commands on host or target disks.
- **Diagnostic Shell**: Provides emergency shell environment with access to diagnostic commands (`help`, `ls`, `cat`, `reboot`).
