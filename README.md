# Baseband Board MCU Anomaly Investigation

> 工程实践与科技创新 IV-A · 接收机基带系统 · TM4C123G LaunchPad

## Problem Statement

| Item | Detail |
|------|--------|
| **Board** | 基带板 (Baseband PCB), self-designed |
| **MCU** | TI TM4C123G (TIVA Cortex-M4 LaunchPad) |
| **Code** | Identical firmware (same binary / same source) |
| **Symptom** | MCU-A works correctly; MCU-B does NOT |
| **Affected Function** | [To fill: which specific function fails? e.g., bit sync / matched filter / ADC / ...] |

## System Context

The baseband system is part of a DPSK communication receiver:

```
[Signal In] → Pre-conditioning (op-amp 4-stage) → ADC (MCU) →
  Matched Filter → Bit Sync Recovery (digital PLL) →
  Sampling & Decision → Differential Decode → [Output]
```

Peripheral: DAC7611 for debug waveform output.

**Test points on PCB**: S1 → S2 → S3 → S4 → ADC, then BCLK-OUT, DECISION-OUT, DECODER-OUT.

## Key Parameters

| Parameter | Value |
|-----------|-------|
| Symbol rate (fb) | 500 bps |
| Oversampling rate (N) | [e.g. 80 / 100] |
| ADC Vmax | 3.3V |
| Carrier frequency | 100 kHz |
| Input signal levels | Logic 0: ~0.5V, Logic 1: ~1.3V (after conditioning) |
| MCU clock | [e.g. 80 MHz PLL] |

## Quick Links

- [Debug Checklist](./checklist.md)
- [Debug Log](./debug-log/)
- [Schematic Reference](./docs/schematic-notes.md)
- [Source Code](./src/)
