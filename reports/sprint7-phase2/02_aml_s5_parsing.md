# ELSEA OS – Sprint 7 Phase 2 Engineering Report 02
# Targeted AML Parser Architecture & `_S5` Sleep Type Extraction

## 1. Executive Summary
ACPI sleep states (S0 through S5) are defined in AML (ACPI Machine Language) byte-code within the DSDT (Differentiated System Description Table) or SSDTs. To determine the exact `SLP_TYPa` and `SLP_TYPb` register values without embedding a bloated multi-megabyte ACPI interpreter, ELSEA OS implements a targeted, defensive AML parser specifically engineered for `Name(_S5, Package() { ... })` extraction.

## 2. AML Grammar and Encoding for `_S5`
In ACPI bytecode, a name declaration for `_S5` is encoded as follows:
- Opcode: `0x08` (`NameOp`)
- NameString: `_S5_` (ASCII: `0x5F`, `0x53`, `0x35`, `0x5F`)
- Value: `PackageOp` (`0x12`)
- PkgLength: Variable length encoding (1 to 4 bytes)
- NumElements: Byte data (`0x02`, `0x03`, or `0x04`)
- Elements: Encoded package elements representing:
  - Element 0: `SLP_TYPa` value
  - Element 1: `SLP_TYPb` value
  - Element 2: Reserved
  - Element 3: Reserved

### AML Integer Data Types
AML elements inside the package can take several integer representations:
- `0x00`: `ZeroOp` -> Value 0
- `0x01`: `OneOp` -> Value 1
- `0xFF`: `OnesOp` -> Value 0xFF
- `0x0A <byte>`: `BytePrefix` -> 8-bit unsigned integer
- `0x0B <word>`: `WordPrefix` -> 16-bit little-endian integer
- `0x0C <dword>`: `DWordPrefix` -> 32-bit little-endian integer

## 3. Targeted Parser Implementation (`parse_aml_byte`)
The ELSEA OS targeted AML decoder parses individual integer bytecodes:
```c
static uint8_t parse_aml_byte(const uint8_t** p, const uint8_t* end) {
    if (*p >= end) return 0;
    uint8_t op = **p;
    (*p)++;
    if (op == 0x00) return 0; // ZeroOp
    if (op == 0x01) return 1; // OneOp
    if (op == 0x0A && *p < end) { // BytePrefix
        uint8_t val = **p;
        (*p)++;
        return val;
    }
    if (op == 0x0B && *p + 1 < end) { // WordPrefix
        uint8_t val = **p;
        *p += 2;
        return val;
    }
    return 0;
}
```

## 4. DSDT Parsing Execution and Live QEMU Results
The kernel scans the DSDT byte payload (length 20,448 bytes) for the pattern:
`0x08, '_', 'S', '5', '_', 0x12`
When located:
1. PkgLength is decoded, bypassing the lead byte encoding length bytes.
2. Element count is retrieved.
3. Element 0 is decoded -> `s_s5_slp_typa`.
4. Element 1 is decoded -> `s_s5_slp_typb`.

### Verification Output
Under live QEMU OVMF execution:
- Target match: `Name(_S5, Package() { 0x00, 0x00, 0x00, 0x00 })`
- `SLP_TYPa`: `0`
- `SLP_TYPb`: `0`
- Log Confirmation: `[ACPI64] DSDT _S5 Object located! TYPa=0, TYPb=0`
- Capability Flag: `ACPI_CAP_S5` asserted.
