# ELSEA OS – Sprint 6 Phase 10: Artifact Manifest & Cryptographic Hashes

## 1. Release Candidate Directory Structure

All release candidate binaries, disk images, logs, and capture files are staged in `release/sprint6-rc1/`:

```
release/sprint6-rc1/
|-- BOOTX64.EFI
|-- disk.img
|-- initrd64.tar
|-- kernel64.bin
|-- SHA256SUMS
|-- test_sprint6_p10.pcap
|-- test_sprint6_p10_serial.log
|-- uefi_desktop_sprint6_p10.png
`-- uefi_disk.img
```

## 2. Cryptographic Checksums (SHA-256)

The canonical checksums recorded in `release/sprint6-rc1/SHA256SUMS` are as follows:

| Filename | SHA-256 Checksum | Size (Bytes) | Description |
| :--- | :--- | :--- | :--- |
| `BOOTX64.EFI` | `1744361b0de7d946ada47e3e2caa30c80108b62bdc88bf7da021591dc802ff87` | 1,594,388 | 64-bit UEFI Long Mode Bootloader |
| `disk.img` | `17533f55c8af24c6ab620c4f6ebfa44bfff9b7133364825b1da3d38470bcdf6f` | 536,870,912 | 32-bit BIOS i386 Persistent Ext2 Disk Image |
| `initrd64.tar` | `91ebc3ad77cfe94547a1ef4d41a882d31960ce07dbddb3cfda3bb9d8085b72b1` | 1,300,480 | User-space Rootfs TAR containing test binaries |
| `kernel64.bin` | `c05a94cc3d4f71c03b273e946bcfa01e4a541906986b883c060fa92c1eeca543` | 278,732 | ELSEA OS 64-bit Kernel Binary |
| `test_sprint6_p10.pcap` | `26ab14385f71433dbf828bb6dbc90f09f6e4898e4044313f68ba9e4ebd9d3a85` | 12,858 | Wire-level packet capture of Phase 10 test execution |
| `test_sprint6_p10_serial.log`| `f1f51aa12828d4cf3f6e3e4b23e7aaa574d3e9c050ac2b38997ebf2fce3f8cfa` | 69,414 | Complete raw serial console log of verification run |
| `uefi_desktop_sprint6_p10.png`| `b90c8d8093475c36e794ec51c73eee57bcd021d415719e98428c0cd3ecbf0bf1` | 103,456 | TrueColor 1024x768 desktop screenshot with 6 windows |
| `uefi_disk.img` | `a51e1e132d09465cdab05d9419bdc9b568e16b942b91a3bb5ee27586ed842693` | 268,435,456 | Complete bootable GPT/FAT32 UEFI disk image |

## 3. Verification Command

To verify the integrity of the release artifacts on host systems:

```bash
cd release/sprint6-rc1
sha256sum -c SHA256SUMS
```

All 8 files verify cleanly (`OK`).
