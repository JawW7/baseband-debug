# Debug Checklist: Same PCB, Same Code, Different MCU Results

> 逐项排查，每完成一项打 ✅ 并记录结果。不要跳过任何一步。

---

## Round 1: Quick Visual / Physical Check (5 min)

- [ ] **Visual inspection**: Any bent pins on LaunchPad connectors (J1-J4)?
- [ ] **Seating**: Is the LaunchPad fully pressed into sockets? Compare insertion depth of MCU-A vs MCU-B.
- [ ] **Solder joints**: Inspect all pads under J1-J4 connectors. Reflow any suspect joints.
- [ ] **Power LED**: Does the LaunchPad power LED light up equally bright on both MCUs?
- [ ] **USB cable**: Swap USB cables between MCU-A and MCU-B.

## Round 2: Power Integrity (10 min)

- [ ] **+5V rail**: Measure at USBCON1/USBCON2. Both MCU-A and MCU-B.
- [ ] **+3.3V rail**: Measure at LaunchPad 3.3V pin. Both MCUs.
- [ ] **Ripple**: Use scope AC coupling to check ripple on 3.3V rail (especially during ADC sampling).
- [ ] **Ground**: Check continuity between LaunchPad GND and power supply GND.
- [ ] **Decoupling caps**: C1-C6 (47uF + 0.1uF) properly soldered near power entry?

## Round 3: Analog Front-End (15 min)

- [ ] **2.5V reference (TL431)**: Measure at U4 output. Should be ~2.5V on both boards.
- [ ] **Signal S1**: Input a known test signal (e.g., 500Hz square wave, 0.5-1.3V). Observe at TP1.
- [ ] **Signal S2**: After DC offset removal stage. Observe at TP2.
- [ ] **Signal S3**: After amplitude scaling stage. Observe at TP3.
- [ ] **Signal S4**: Final conditioned signal to ADC pin. Observe at MCU ADC input.
- [ ] **Compare all 4 test points** between MCU-A and MCU-B boards with SAME input signal.

## Round 4: MCU Clock & Timing (15 min)

- [ ] **Crystal oscillator**: Does the LaunchPad use external crystal or internal oscillator? Check configuration.
- [ ] **System clock**: Verify actual system clock frequency (use a spare GPIO toggle in a timer ISR).
- [ ] **Timer interrupt period**: Measure on scope. Should be exactly `1/(N × fb)` = `1/(N × 500)` seconds.
- [ ] **ISR execution time**: Use the GPIO toggle method described in the guidance doc (set low at ISR start, high at end). Measure pulse width on scope.
- [ ] **ISR overrun risk**: If ISR time > timer period, you have a timing violation.

## Round 5: ADC Behavior (15 min)

- [ ] **ADC reference voltage**: Internal 3.3V or external? Same on both MCUs?
- [ ] **ADC sampling timing**: Is ADC triggered in timer ISR? Verify timing sequence.
- [ ] **ADC conversion complete**: Are you polling or waiting long enough for conversion to finish?
- [ ] **ADC raw values**: Output raw ADC values via DAC7611 for same input signal. Compare MCU-A vs MCU-B.
- [ ] **Pin assignment**: Double-check `GPE1` is the ADC pin used. Any pin mux conflicts?

## Round 6: Algorithm Verification (20 min)

- [ ] **Matched filter output**: DAC out the sliding-average result. Compare waveforms between MCUs.
- [ ] **Bit sync (digital PLL)**: Output recovered bit clock on BCLK-OUT. Compare phase jitter.
- [ ] **Edge detection**: DAC out the edge-detection signal (S1 equivalent in code). Compare.
- [ ] **Sampling decision**: Output DECISION-OUT. Compare with input.
- [ ] **Differential decode**: Output DECODER-OUT. Compare final result.

## Round 7: MCU Silicon Variation (15 min)

- [ ] **Batch/lot code**: Read the markings on both TM4C123G chips. Same batch?
- [ ] **Swap test**: Put MCU-A's LaunchPad on MCU-B's PCB slot, and vice versa. Does the problem follow the MCU or the board?
- [ ] **Flash verification**: Read back flash content from both MCUs and binary-compare.
- [ ] **Temperature**: Touch both MCUs during operation. Any significant temperature difference?

## Round 8: Edge Cases & Marginal Design

- [ ] **Floating inputs**: Any unused GPIO configured as input without pull-up/pull-down?
- [ ] **Startup race condition**: Add a 100ms delay at the very start of `main()` before any peripheral init.
- [ ] **Uninitialized variables**: Check all global/static variables are explicitly initialized.
- [ ] **Stack overflow**: Increase stack size in linker script and test.
- [ ] **Interrupt priority**: Any nested interrupt conflict?
- [ ] **Watchdog timer**: Is WDT accidentally enabled on one MCU but not the other?

---

## Findings Summary

| Round | Check Item | MCU-A Result | MCU-B Result | Notes |
|-------|-----------|-------------|-------------|-------|
| | | | | |
| | | | | |

## Root Cause (to fill after investigation)

[ ]

## Solution Applied

[ ]
