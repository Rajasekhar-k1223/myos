# ELSEA OS Sprint 5 Phase 5: Bounded HID Report Descriptor Parser

## 1. Overview and Security Objectives

The USB HID Report Descriptor is a variable-length byte sequence describing the exact format, fields, units, and ranges of data reports sent by a human interface device. Because report descriptors are supplied directly by untrusted hardware peripherals or potentially compromised USB devices, parsers in kernel mode represent a high-risk attack surface prone to:
- Buffer over-reads and out-of-bounds pointer indexing.
- Deep or infinite recursion via nested collections.
- Integer overflow during report size and bit count computations.
- Resource exhaustion through oversized descriptors.

ELSEA OS implements a strictly bounded, non-recursive, memory-safe HID Short Item Report Descriptor parser (`src/arch/x86_64/drivers/usb/hid/hid_parser.c` and `hid_parser.h`).

---

## 2. Short Item Encoding and Format

Report descriptors consist of sequentially packed items. Standard items are encoded as **Short Items** (1 to 5 bytes):

```
+---------------+-------------------+
|    Byte 0     |   Bytes 1 .. 4    |
| Item Header   |   Payload Data    |
+---------------+-------------------+
```

### Item Header Format (Byte 0)
- **Bits 1:0 (`bSize`)**: Data size code.
  - `0`: 0 data bytes.
  - `1`: 1 data byte.
  - `2`: 2 data bytes.
  - `3`: 4 data bytes.
- **Bits 3:2 (`bType`)**: Item type.
  - `0`: Main Item.
  - `1`: Global Item.
  - `2`: Local Item.
- **Bits 7:4 (`bTag`)**: Specific item tag identifier.

---

## 3. Supported Items and Tags

The parser processes all essential HID specification Short Items:

| Tag | Type | Item Name | Purpose in ELSEA OS |
| :---: | :---: | :--- | :--- |
| `0x00` | Global | **Usage Page** | Identifies functional domain (Generic Desktop `0x01`, Button `0x09`, Keyboard `0x07`) |
| `0x00` | Local | **Usage** | Specific control identifier (Pointer `0x01`, Mouse `0x02`, Keyboard `0x06`, X `0x30`, Y `0x31`, Wheel `0x38`) |
| `0x01` | Global | **Logical Minimum** | Lower bound of data value (signed/unsigned) |
| `0x02` | Global | **Logical Maximum** | Upper bound of data value (signed/unsigned) |
| `0x07` | Global | **Report Size** | Size of each field in bits |
| `0x08` | Global | **Report ID** | Prefix byte for multi-report interfaces |
| `0x09` | Global | **Report Count** | Number of data fields |
| `0x08` | Main | **Input** | Defines an input report field (bit tally updated) |
| `0x09` | Main | **Output** | Defines an output report field |
| `0x0A` | Main | **Collection** | Opens logical/physical hierarchy (increments depth) |
| `0x0C` | Main | **End Collection** | Closes hierarchy (decrements depth) |

---

## 4. Bounding and Safety Guardrails

To prevent hardware exploits and kernel faults, the parser enforces strict safety boundaries:

1. **Maximum Descriptor Size**: Clamped to `HID_PARSER_MAX_SIZE = 512` bytes. Traversal terminates immediately at 512 bytes.
2. **Buffer Over-read Prevention**: Before reading payload data, the parser checks:
   $$i + 1 + \text{data\_len} \le \text{length}$$
   If violated, returns `error -3` (Truncated Descriptor).
3. **Nesting Depth Limitation**: Maximum collection depth is capped at `HID_PARSER_MAX_DEPTH = 8`. If an incoming descriptor nests deeper than 8 levels, returns `error -4` (Excessive Nesting).
4. **Collection Balance Check**:
   - Encountering `End Collection` when `depth == 0` returns `error -5` (Unmatched End Collection).
   - Ending descriptor traversal with `depth != 0` returns `error -6` (Unclosed Collection).
5. **Zero Dynamic Allocation**: The parser executes entirely on stack memory using a static `hid_report_info_t` output structure without invoking kernel heap or DMA allocators.

---

## 5. Verification Suite Results

The parser test suite (`hid_parser_test()`) runs 5 verification tests on boot:
- **Test 1**: Decodes standard Boot Keyboard Report Descriptor $\to$ **PASS**
- **Test 2**: Decodes standard Boot Mouse Report Descriptor with X/Y/Wheel $\to$ **PASS**
- **Test 3**: Rejection of excessive collection depth (>8) with error `-4` $\to$ **PASS**
- **Test 4**: Rejection of truncated descriptor item with error `-3` $\to$ **PASS**
- **Test 5**: Rejection of unclosed collection with error `-6` $\to$ **PASS**
