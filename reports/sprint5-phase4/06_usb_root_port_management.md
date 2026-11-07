# ELSEA OS Sprint 5 Phase 4: USB Root Port Management

## 1. Root Port Discovery and Port Register Mapping

The xHCI host controller integrates an internal Root Hub. Each external physical USB receptacle or internal hardware link connects to a Root Port managed by a dedicated Port Status and Control register (`PORTSC`).

### Register Indexing:
- Total root ports $N$ is reported by `HCSPARAMS1` bits 31:24 (`MaxPorts`).
- On QEMU with `qemu-xhci`, $N = 8$ (typically 4 USB 2.0 ports and 4 USB 3.0 ports).
- On Intel Core Ultra Series 2 (Arrow Lake-H), $N$ can range up to 16-20 root ports across USB 2.0, USB 3.2 Gen 2x1, and Thunderbolt 4 / USB4 controllers.
- Register address for Port $p \in [1, N]$:
  $$\text{PORTSC}(p) = \text{op\_base} + 0x400 + (p - 1) \times 0x10$$

---

## 2. Port Status and Control (`PORTSC`) Flags

The `PORTSC` register contains write-1-to-clear status change bits, operational controls, and connection status:

| Bit | Name | Function |
| :---: | :--- | :--- |
| **0** | `CCS` | **Current Connect Status**: 1 = Device connected, 0 = No device |
| **1** | `PED` | **Port Enabled/Disabled**: 1 = Enabled (transfers allowed), 0 = Disabled |
| **4** | `PLS` | **Port Link State** (Bits 8:5): e.g. 0 = U0 (Active), 7 = Polling, 5 = RxDetect |
| **9** | `PP` | **Port Power**: 1 = Port powered on, 0 = Off |
| **10:13**| `Port Speed`| Protocol speed of connected device |
| **17** | `CSC` | **Connect Status Change** (W1C): 1 = Connection state changed |
| **21** | `PRC` | **Port Reset Change** (W1C): 1 = Port reset completed |
| **22** | `PLC` | **Port Link State Change** (W1C) |
| **23** | `CEC` | **Config Error Change** (W1C) |

> [!CAUTION]
> The xHCI specification requires that when writing to `PORTSC`, software must preserve control bits but write 0 to RW1C bits (bits 17, 18, 20, 21, 22) unless explicitly acknowledging a change. Writing 1 clears the status flag.

---

## 3. Port Discovery and Reset Sequence

ELSEA OS implements port discovery and reset in `xhci64_probe_ports()`:

### Step 1: Power On Ports
For every port $p \in [1, \text{max\_ports}]$, software verifies `PORTSC.PP` (Port Power). If `PP == 0`, software sets `PP = 1` and waits 20 ms for power stabilization.

### Step 2: Check Connection Status
Software reads `PORTSC`:
- If bit 0 (`CCS`) is 1, a physical device is present.
- If `CCS == 0`, the port is unoccupied; proceed to next port.

### Step 3: Issue Port Reset
For connected ports, a USB Bus Reset must be asserted to transition the device into the default USB address state:
- **USB 2.0 / USB 1.1 Ports**: Assert `PORTSC.PR` (Port Reset, bit 4). The host controller drives SE0 bus reset signaling.
- **USB 3.0 / SuperSpeed Ports**: Perform Warm Reset or Hot Reset via `PORTSC.WPR` or link state transition.
- Software polls `PORTSC.PRC` (Port Reset Change, bit 21) or waits for `PR` to clear back to 0 (typically 10-20 ms).
- Software writes `1` to `PORTSC.PRC` to clear the change condition.

### Step 4: Speed Identification
Once reset completes, `PORTSC.PED` (Port Enabled) becomes 1, and bits 13:10 report the negotiated line rate:
- `1` = **Full Speed** (12 Mbps, USB 1.1)
- `2` = **Low Speed** (1.5 Mbps, USB 1.0)
- `3` = **High Speed** (480 Mbps, USB 2.0)
- `4` = **SuperSpeed** (5 Gbps, USB 3.0)
- `5` = **SuperSpeedPlus** (10 Gbps, USB 3.1/3.2)

In our verification environment:
- Port 5: Detected connected device at **High Speed (480 Mbps)** (QEMU USB Tablet / Mouse).
- Port 6: Detected connected device at **High Speed (480 Mbps)** (QEMU USB Keyboard).
- Both ports transitioned to Enabled state with clear link indicators.
