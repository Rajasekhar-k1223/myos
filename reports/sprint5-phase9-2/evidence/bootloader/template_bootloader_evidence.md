# Evidence Template: UEFI Bootloader Entry & Handoff
**Subsystem:** UEFI Bootloader (`BOOTX64.EFI`)  
**Status:** `BLOCKED_OPERATOR` (Awaiting physical hardware execution)  

## Metadata
- **Date/Time:** *[YYYY-MM-DD HH:MM:SS UTC]*
- **Host Machine:** Intel Core Ultra 7 255H (16 Cores, UEFI Class 3)
- **Artifact Tested:** `BOOTX64.EFI` (SHA-256: `74592397051533b04f5a539b61c4dd8ac1095bd80498ad769de1166c6a91f6b5`)
- **Operator:** *[Operator Name]*

## Observed Output Checklist
- [ ] Screen clears on USB boot selection.
- [ ] `[UEFI-LOADER]` diagnostic banner appears.
- [ ] Watchdog timer cancelled successfully.
- [ ] GOP linear framebuffer mode reported (e.g. 1280x800x32 or 1920x1200x32).
- [ ] Memory map enumerated without error.
- [ ] `ExitBootServices` called and returns `EFI_SUCCESS`.

## Raw Serial / Video Log
```text
[Paste physical console or serial output here]
```

## Photograph Attachment
- Filename: `bootloader_screen.jpg` (Place photograph of laptop screen in this directory)
