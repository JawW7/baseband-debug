# Baseband Board Schematic Reference Notes

> Extracted from: 基带板电气原理图（学生版）.pdf (2022-02-20)

## Power

| Rail | Source | Notes |
|------|--------|-------|
| +5V | Banana plug (四角香蕉插头) from底板 | C1, C4 (47uF) + C2, C3 (0.1uF) |
| -5V | Banana plug from底板 | C5, C6 (0.1uF) |
| +2.5Vref | TL431 (U4), R2=390Ω to +5V | Reference for op-amp biasing |

## Signal Chain: Pre-conditioning (4 stages)

| Stage | Op-Amp | Function | Signal |
|-------|--------|----------|--------|
| Input | — | Signal from COSTAS | SigIn (AC-coupled?) |
| S1 | U2A (1/2 TLV2372) | DC offset removal (减法) | {0.5V, 1.3V} |
| S2 | U2B (2/2 TLV2372) | Level shift to bipolar | {-0.4V, +0.4V} |
| S3 | U3A (1/2 TLV2372) | Amplitude scaling (peak-to-peak adjust) | {-Vmax/6, +Vmax/6} |
| S4 | U3B (2/2 TLV2372) | DC bias addition + protection | {Vmax/3, 2Vmax/3} |

- Vmax = ADC full-scale = 3.3V
- S4 connects to MCU ADC pin: **GPE1**
- D1 (1N4148) + R9 (68Ω): negative voltage protection for MCU pin

## TM4C123G LaunchPad Interface

### J1-TM4 (left header, pin 1-10)
| Pin | Signal |
|-----|--------|
| 1 | (GND?) |
| 2 | (GND?) |
| 3 | |
| ... | |

### J2-TM4 / J3-TM4 / J4-TM4

Key signal assignments (from schematic annotations):

| Signal | MCU Pin | Direction |
|--------|---------|-----------|
| ADC input (S4) | GPE1 (ADC) | Input |
| DAC /CS | GPD0 | Output |
| DAC CLK | GPD1 | Output |
| DAC SDI | GPD2 | Output |
| DAC /LD | GPD3 | Output |
| BCLK-OUT (recovered bit clock) | — | Output |
| DECISION-OUT (after sampling decision) | GPA2 | Output |
| DECODER-OUT (after differential decode) | GPA3 | Output |

## DAC7611 Interface

| Pin | Function | Connect to |
|-----|----------|-----------|
| /CS | Chip select | GPD0 |
| CLK | Serial clock | GPD1 |
| SDI | Serial data in | GPD2 |
| /LD | Load DAC register | GPD3 |
| /CLR | Clear (active low) | GND |
| VOUT | Analog output | TP4 (test point) |
| VDD | Power | +5V |

- C7 (0.1uF), C8 (47uF) decoupling

## USB Power

Two USB connectors (USBCON1, USBCON2) can power the LaunchPad independently during debugging. Only ±5V from底板 during full system test.

## TL431 Reference

- U4 (TL431): 2.5V precision reference
- R2 = 390Ω to +5V
- Used for DC biasing in pre-conditioning stages
- Voltage dividers create intermediate reference levels

## Key Test Points

| TP | Signal |
|----|--------|
| TP1 | Signal after stage 1 (S1?) |
| TP2 | S2 |
| TP3 | S3 |
| TP4 | DAC7611 output |
| TP5 | DAC control signals test point |
| P7, P8, P9, P10 | Jumpers/shorting blocks? |
| P11 (BCLK-OUT) | Recovered bit clock output |
| P12 (DECISION-OUT) | Post-sampling-decision output |
| P13 (DECODER-OUT) | Post-differential-decode output |
