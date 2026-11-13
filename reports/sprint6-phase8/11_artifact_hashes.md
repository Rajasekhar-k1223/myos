# ELSEA OS – Sprint 6 Phase 8: Native Network Manager
## Cryptographic Artifact Hashes (SHA-256)

All binary artifacts, disk images, wire captures, serial logs, and visual evidence produced during Sprint 6 Phase 8 verification are cataloged below:

| Artifact Path | SHA-256 Checksum | Description |
| :--- | :--- | :--- |
| `kernel64.bin` | `ab9072412b1d2cfc6bb35eb662aa4b8c98544333b1a7a40f865b451190af30a0` | Stripped flat x86-64 Long Mode kernel binary |
| `initrd64.tar` | `af542a6cc4c0c8390ec49d4556061036da5ec1400fc9607bae7fd2db6bfb149b` | Initial ramdisk containing Phase 8 user-space utilities |
| `reports/sprint6-phase8/evidence/uefi_desktop_sprint6_p8.png` | `c0985bab62fe1bce01950e126b9ab8cec3016c3a6eccb72226c0b33087884632` | Desktop capture with Network Manager active |
| `reports/sprint6-phase8/evidence/test_sprint6_p8.pcap` | `81adca11ce34b055c3de2ea0aaf58b13fd4729f7f3d8886be79d48e32141342b` | Wire packet capture containing test network traffic |
| `reports/sprint6-phase8/evidence/test_sprint6_p8_serial.log` | `d1817f9cb8a6c7220ecd9c138233532ce31c3ec3a2f8646f91b6826235f70b7f` | Complete QEMU serial output log |
| `reports/sprint6-phase8/test_results.json` | `72ce3100bf4bcc10715d9a138fd0d715de870e0a5a93afe13d211f22a0ffad77` | Structured machine-readable test results |

All hashes are verified immutable and committed into the engineering repository.
