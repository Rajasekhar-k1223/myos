# ELSEA OS – Sprint 5 Phase 3: High-Precision Timer Calibration & Scheduler Integration
**Report ID**: `06_high_precision_timer_calibration_and_scheduler_integration.md`  
**Date**: November 7, 2026  
**Subsystem**: Interrupt Management / Local APIC Timer / HPET Calibration / Scheduler  
**Status**: COMPLETED & VERIFIED

---

## 1. Architectural Motivation

The legacy 8254 Programmable Interval Timer (PIT) has significant architectural limitations:
1. Operates over legacy I/O ports (`0x40`/`0x43`) which incur ~1 µs bus latency per access.
2. Cannot be programmed independently per core for future SMP scheduling.
3. Often omitted or emulated poorly on modern Class 3 UEFI firmware.

The **Local APIC Timer** resides directly on the CPU die, runs at CPU bus or core frequency, provides sub-nanosecond precision, and introduces zero I/O bus contention.

---

## 2. Dynamic Frequency Calibration Pipeline

Because the Local APIC timer frequency depends on the motherboard core/bus clock and is not fixed by architectural specification, the kernel must dynamically calibrate it against a known time reference.

ELSEA OS implements a **two-tier calibration pipeline**:
1. **Tier 1 (Primary)**: ACPI High Precision Event Timer (HPET).
2. **Tier 2 (Fallback)**: 8254 PIT Channel 2 hardware countdown.

```mermaid
flowchart TD
    Start[Timer Calibration Start] --> CheckHPET{HPET Present in ACPI?}
    CheckHPET -- Yes --> MapHPET[Map HPET MMIO 0xFED00000]
    MapHPET --> ReadPeriod[Read Period in Femtoseconds]
    ReadPeriod --> TargetTicks[Calculate 10 ms Target Ticks]
    TargetTicks --> StartAPIC[Start APIC Count from 0xFFFFFFFF]
    StartAPIC --> WaitHPET[Wait for 10 ms HPET Elapsed]
    WaitHPET --> StopAPIC[Read APIC Count: Delta = 10 ms Ticks]
    StopAPIC --> CalibSuccess[Calibrated via HPET]

    CheckHPET -- No --> PITFallback[PIT Channel 2 Fallback]
    MapHPET -- Fail --> PITFallback
    PITFallback --> SetupPIT[Configure Port 0x43/0x42 for 10 ms]
    SetupPIT --> StartAPIC2[Start APIC Count from 0xFFFFFFFF]
    StartAPIC2 --> WaitPIT[Poll Port 0x61 Bit 5]
    WaitPIT --> StopAPIC2[Read APIC Count: Delta = 10 ms Ticks]
    StopAPIC2 --> CalibSuccess2[Calibrated via PIT]
```

### HPET Calibration Formula:
- HPET Main Counter Clock Period $T_{\text{clk}}$ read from `GEN_TIM_CAP_ID[63:32]` (in femtoseconds: $10^{-15}\text{ s}$).
- For a 10 ms interval ($\Delta t = 10 \times 10^{-3}\text{ s} = 10^{13}\text{ fs}$):
  $$\text{HPET Target Ticks} = \frac{10^{13}}{T_{\text{clk}}}$$
- In QEMU verification:
  - Discovered APIC timer count over 10 ms: **629,378 ticks**.
  - Calibrated Local APIC Bus Frequency: **1,007 MHz**.
  - Divider configuration: **Divide by 16** (`APIC_REG_TIMER_DIV = 0x03`).

---

## 3. Local APIC Timer Configuration

Once calibrated, the timer is configured in **Periodic Mode**:
1. `APIC_REG_TIMER_DIV`: Programmed with `0x03` (Divide by 16).
2. `APIC_REG_LVT_TIMER`: Programmed with `0x00020040`:
   - Bit 17 = `1`: Periodic Mode (reloads `INITCNT` automatically).
   - Bit 16 = `0`: Unmasked.
   - Bits 7:0 = `0x40`: Vector `64` (`APIC_TIMER_VECTOR`).
3. `APIC_REG_TIMER_INITCNT`: Programmed with `629,378` (ticks per 10 ms).
4. **Logical Scheduler Frequency**: Strictly maintained at **100 Hz** (1 tick = 10 ms).

---

## 4. Preemptive Scheduler Integration

When vector `0x40` fires:
1. Control reaches `isr64` entry stub in `isr64.S`.
2. Registers are pushed, and `exception_handler64` is called with `registers64_t*`.
3. Vector `64` dispatches to `apic_timer64_handler(regs)`:
   - Increments `s_timer_status.total_ticks`.
   - Invokes `scheduler64_tick(regs)`.
4. In `scheduler64_tick()`:
   - `g_uptime_ticks` advances by 1.
   - Sleeping processes are updated.
   - `interrupt_send_eoi(regs->int_no)` writes `0` to `APIC_REG_EOI` (`0xB0`).
   - Time slice remaining is decremented (`--g_time_slice_remaining`).
   - When time slice reaches 0, `scheduler64_switch(regs)` selects the next ready process.

Because the APIC EOI is sent **prior to task switching**, preempted tasks do not leave the APIC interrupt pending, guaranteeing zero deadlocks across context switches.

---

## 5. Verification Results

In automated validation:
- `[PASS] TIMER-01`: HPET-based calibration verified at 1007 MHz.
- `[PASS] TIMER-02`: Periodic 100 Hz tick active on vector `0x40`.
- `[PASS] TIMER-03`: Timer verification suite 2/2 passed.
- `[PASS] USER-01`: Uptime ticks advance normally in Ring 3 userspace (verified at 20 ms, 40 ms, 100 ms).

---
*End of Report 06.*

