# ELSEA OS – Sprint 6 Phase 9: Network Security & Reliability Certification
## Report 19: Artifact Manifest & Cryptographic Hashes

### 1. Evidence Artifacts
| Artifact Path | Size (Bytes) | SHA-256 Checksum | Description |
| :--- | :--- | :--- | :--- |
| `reports/sprint6-phase9/evidence/test_sprint6_p9.pcap` | 8,709 | `4e4bbb1f527e90798860b2730d9126a76c7b3b4495579847cc71adb5d7975c9b` | Full PCAP packet capture (61 frames) |
| `reports/sprint6-phase9/evidence/test_sprint6_p9_serial.log` | 64,118 | `c3aef44ceacd06edeac22a18a5090860a6dadde5d9ec4acccbd62f23854aeba0` | Complete QEMU execution serial trace |
| `reports/sprint6-phase9/evidence/uefi_desktop_sprint6_p9.png` | 103,408 | `139d2186f960783ec44ce2d05d4044df06c5c22467ce3ce9055fac7b73ac87d5` | Live 1280x800 desktop screenshot |
| `reports/sprint6-phase9/test_results.json` | 9,842 | `001a1e0b51ad982b6833777d12f3d2f2ea41399f9c065f4ffc189b275bf97825` | Structured test results report |

### 2. Core Source Code Artifacts
| Source File | SHA-256 Checksum | Subsystem Description |
| :--- | :--- | :--- |
| `src/arch/x86_64/crypto/crypto_prng64.c` | `057d2f05f34660248f2cccaf347d72a69298ec9a0484ecf74f98abff5cbf9ee8` | CSPRNG, SipHash-2-4 ISN generator, RDRAND/RDSEED |
| `src/arch/x86_64/crypto/crypto_prng64.h` | `902a376faa3411f7246bb5ca4368dcfbeab33ec6b3f387c8951a36a31f94f8e5` | CSPRNG interface definitions & SipHash structures |
| `src/user64/test_security64.c` | `22063b9b348ae1a38a0af6edb6762540a896e2e5bd98003a7891ed5b01b870d4` | 11-subtest Ring 3 security verification binary |
| `test_sprint6_phase9_security.py` | `51c11a830ce3763ffcf68df9456c3492507985983335411345822ac8fdf5b7d9` | 35-item automated test harness |
