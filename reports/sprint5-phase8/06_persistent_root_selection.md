# ELSEA OS Sprint 5 Phase 8: Persistent Root Selection & Transition

## 1. Selection Strategy
The root selection engine selects the optimal root filesystem based on validated metadata rather than enumeration order:
1. **Explicit Preference**: System configuration preference (e.g. boot command line or configuration token).
2. **Best-Scored Partition**: Evaluates candidate with verified root directory structures and valid superblock geometry.
3. **Initrd Fallback**: If no partition contains a verified EXT2 hierarchy, the system falls back safely to the initial RAM disk (TAR initrd).

## 2. Atomic Transition Protocol
- Staging mount at `/mnt/ext2` in VFS.
- Verification of essential directories (`/bin`, `/etc`).
- Atomic switch of VFS root from initrd to EXT2 using `vfs64_switch_root("/mnt/ext2")`.
- RAM disk preserved at `/initrd` for emergency access and recovery.
- Host configuration loaded via `sysconfig64_init()`.
- PID 1 launches seamlessly in Ring 3 after root switch.
