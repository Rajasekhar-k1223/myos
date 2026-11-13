# ELSEA OS – Sprint 7 Phase 2.1: Engineering Report 03
# Targeted AML Parser Scope, Syntax Coverage & Hardened Extraction

## 1. Context & Architectural Rationale

Full ACPI Machine Language (AML) interpreters (such as Intel ACPICA) comprise hundreds of thousands of lines of code, implementing full object trees, deferred execution, concurrency primitives, dynamic scopes, and method evaluation.

For the security posture and microkernel/minimalist architecture of ELSEA OS, embedding a full AML interpreter into Ring 0 introduces immense attack surface. Instead, ELSEA OS implements a **Targeted AML Bytecode Parser** strictly scoped to extract static hardware configuration objects—specifically the `_S5` System Sleep State package.

## 2. AML `_S5` Package Specification

Under ACPI Specification Section 7.3.4, the `_S5` object defines the sleep type values required to transition the platform to the Soft Off state:

```aml
Name (\_S5, Package (0x02)
{
    0x00,  // SLP_TYPa value (bits 10-12 in PM1a_CNT)
    0x00,  // SLP_TYPb value (bits 10-12 in PM1b_CNT)
})
```

In AML binary bytecode, this is encoded as:
- NameOp: `0x08`
- NameString: `"_S5_"` (`0x5F 0x53 0x35 0x5F`)
- PackageOp: `0x12`
- PkgLength: Variable encoding (1 to 4 bytes)
- NumElements: `0x02` or greater
- Elements: BytePrefix (`0x0A <val>`) or ConstData (`0x00`, `0x01`)

## 3. Targeted AML Parser Implementation (`acpi64_extract_s5_from_aml`)

The parser scans the DSDT bytecode payload safely:
1. **Bounds Enforcement**:
   - Every read is guarded by `offset < length`. No pointer arithmetic exceeds table bounds.
2. **Signature Matching**:
   - Searches for pattern `0x08, '_', 'S', '5', '_'`.
3. **Package Decoding**:
   - Validates opcode `0x12` (PackageOp).
   - Skips the PkgLength stream length encoding (handles multi-byte lead bytes `0x40-0xFF`).
   - Reads element count. If element count $< 2$, returns `-2` (malformed package).
4. **Element Extraction**:
   - Supports `BytePrefix` (`0x0A`), `WordPrefix` (`0x0B`), `DWordPrefix` (`0x0C`), `ZeroOp` (`0x00`), and `OneOp` (`0x01`).
5. **Architectural Bounds Validation (Hardening)**:
   - ACPI Specification restricts `SLP_TYPx` to a 3-bit value (range 0 to 7).
   - Bit position: bits 10–12 of `PM1_CNT`.
   - **Critical Rule**: If `SLP_TYPa > 7` or `SLP_TYPb > 7`, the parser rejects the package and returns `-3` (`ERR_OUT_OF_RANGE`).
   - This prevents corruption of bit 13 (`SLP_EN`) or reserved register fields.

## 4. Parser Limitations & Non-Goals

| Feature | Support in ELSEA OS Phase 2.1 | Rationale / Mitigation |
|---|---|---|
| Static `Name(\_S5, ...)` | **Supported** | Standard ACPI table representation |
| Method-based `Method(\_S5)` | *Unsupported* | Some server firmware calculates `_S5` dynamically. Documented limitation; fallback to defaults if validated. |
| OpRegion execution | *Unsupported* | Requires full AML VM; out of scope. |
| Embedded AML bytecode modification | *Prohibited* | DSDT memory is treated as strictly read-only. |

## 5. Verification Results

| Test ID | Test Condition | Injected Payload | Expected Result | Actual Result |
|---|---|---|---|---|
| HARDEN-AML-MISSING-01 | Missing `_S5` in DSDT | Buffer with no `_S5` marker | Returns `-2`, no crash | PASSED (rc = -2) |
| HARDEN-AML-OOB-01 | Out-of-Range SLP_TYP | `SLP_TYPa = 8`, `SLP_TYPb = 0` | Returns `-3`, rejected | PASSED (rc = -3) |
| HARDEN-AML-VALID-01 | Standard `_S5` Package | `TYPa = 0`, `TYPb = 0` | Decoded, values set | PASSED (TYPa=0, TYPb=0) |
