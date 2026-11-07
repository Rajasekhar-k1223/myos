# Evidence Template: Storage Discovery & Host Disk Safety
**Subsystem:** PCIe NVMe Storage, Unified Block Manager, Read-Only Safety Gates  
**Status:** `BLOCKED_OPERATOR` (Awaiting physical hardware execution)  

## Metadata
- **Date/Time:** *[YYYY-MM-DD HH:MM:SS UTC]*
- **Host Internal SSD Model:** *[e.g. Micron 2400 / Samsung PM9A1]*
- **External USB Media:** *[e.g. SanDisk Ultra 32GB]*

## Safety & Functionality Checklist
- [ ] Internal NVMe SSD enumerated on PCI bus (`Class 0x010802`).
- [ ] NVMe Identify Controller parsed model and serial string without error.
- [ ] Internal Windows drive partition table was NOT mounted or inspected.
- [ ] ZERO write commands issued to internal SSD.
- [ ] Disposable USB flash drive detected and mounted for persistent rootfs.
- [ ] Common block layer gate returned `BLOCK_ERR_READONLY (-5)` on write attempts.

## Output of `storage_info` Command
```text
[Paste output of storage_info or kernel storage log here]
```
