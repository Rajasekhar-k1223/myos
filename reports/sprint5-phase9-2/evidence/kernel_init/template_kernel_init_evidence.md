# Evidence Template: Kernel Initialization & Architecture
**Subsystem:** Long-Mode Kernel (`kernel64.bin`), PMM64, VMM64, APIC, ACPI  
**Status:** `BLOCKED_OPERATOR` (Awaiting physical hardware execution)  

## Metadata
- **Date/Time:** *[YYYY-MM-DD HH:MM:SS UTC]*
- **Host Machine:** Intel Core Ultra 7 255H
- **Artifact Tested:** `kernel64.bin` (SHA-256: `e318ce56150c93ac6ac2ae834ddda003d49375ca172bf694b2a7e98c26f45a97`)

## Verification Checklist
- [ ] Kernel entry at physical `0x01000000` reached.
- [ ] ABI v3 Magic `0x454C5345` and Version 3 validated.
- [ ] GDT64 and IDT64 loaded.
- [ ] 4-level paging initialized with NX bit active.
- [ ] ACPI 2.0+ XSDT, MADT, FADT, HPET discovered.
- [ ] Local APIC timer calibrated against HPET (100 Hz periodic).
- [ ] Legacy 8259 PIC masked (Ports `0x21`/`0xA1` = `0xFF`).

## Raw Console Log
```text
[Paste kernel initialization log output here]
```
