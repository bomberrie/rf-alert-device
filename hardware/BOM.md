# Bill of Materials

Board size: `85.0 x 55.0 x 1.6 mm`, 4-layer FR4 (`JLC04161H-7628`, ENIG).  
Full CSV with all passives (103 line items, 135 total parts): [`BOM.csv`](./BOM.csv)

## Connectors, Shielding & HMI

| Designator | Qty | Value / Description | Package | Manufacturer | MPN | Notes |
| :--- | :---: | :--- | :--- | :--- | :--- | :--- |
| `J1` | 1 | SMA Female Edge-Launch `50 Ω` (1.6 mm) | `SMA_EdgeLaunch_1.6mm` | TE Connectivity | `5-1814400-1` | Left edge `(0.0, 27.5)` |
| `J2` | 1 | USB-C 16-Pin SMD Receptacle | `USB_C_Receptacle_GCT_USB4105` | GCT | `USB4105-GF-A` | Right edge `(85.0, 15.0)` |
| `J3` | 1 | 2-Pin R/A Automotive Power Header | `Molex_Micro-Fit_3.0_43650-0200` | Molex | `43650-0200` | Right edge `(85.0, 38.0)` |
| `J4` | 1 | 4-Pin `2.54 mm` SWD Header (`DNP`) | `PinHeader_1x04_P2.54mm_Vertical` | Samtec | `TSW-104-07-G-S` | Bottom `L4` |
| `DISP1` | 1 | `0.96"` `128x64` I2C OLED (`SSD1306`) | `OLED_0.96_I2C_4Pin` | Generic / Solomon | `SSD1306_096_I2C_MOD` | Window `(52.0, 26.0)` |
| `BZ1` | 1 | `12 mm` Passive Piezo Sounder | `Buzzer_12mm_PS1240P02BT` | TDK | `PS1240P02BT` | `(20.0, 20.0)`, `2.7 kHz` |
| `SW1` | 1 | `6x6 mm` SMD Tactile Switch | `SW_SPST_B3FS-1000P_6x6mm` | Omron | `B3FS-1000P` | `(76.0, 27.5)` |
| `D1..D8` | 8 | Addressable RGB LED | `LED_SK6812_MINI_3535` | Opsco | `SK6812-MINI-E` | `Y=48.0`, `X=16.00..69.00` |
| `D9` | 1 | Green Status LED (`570 nm`) | `LED_0603_1608Metric` | Lite-On | `LTST-C190KGKT` | `PB11` via `470 Ω` |
| `SH1` | 1 | RF Shield Can (`32.0 x 15.0 x 3.5 mm`) | `Shield_RF_32x15mm_Clips` | Harwin / Wurth | `S1711-46R` (x8) + `WE-SHC` | `X=3..35, Y=28..43` |
| `MH1..MH4` | 4 | `M2.5` Plated GND Holes (`Ø2.7 / 5.5 mm`) | `MountingHole_2.7mm_M2.5_Pad` | Mechanical | `N/A` | `(4,4)`, `(81,4)`, `(4,51)`, `(81,51)` |

## RF Front-End & Analog Chain

| Designator | Qty | Value / Description | Package | Manufacturer | MPN | Notes |
| :--- | :---: | :--- | :--- | :--- | :--- | :--- |
| `D10` | 1 | RF ESD Diode (`0.2 pF`, `±25 kV`) | `TSLP-2-20_1.0x0.6mm` | Infineon | `ESD112B102ELE6327XTMA1` | `J1` input shunt |
| `FL1, FL2` | 2 | `382.5 MHz` (`5 MHz` BW) TETRA SAW | `SAW_3.8x3.8mm_6Pin` | Anatech Electronics | `AM382S838` | Confirm stock/pinout before fab |
| `FL3` | 1 | `DC-400 MHz` LTCC Harmonic LPF | `FV1206_3216Metric` | Mini-Circuits | `LFCN-400+` | Suppresses harmonics & LTE |
| `U1, U2` | 2 | Low-NF LNA (`+18.8 dB`, `0.85 dB` NF) | `SOT-343_SC-70-4` | Mini-Circuits | `PSA4-5043+` | `+3.3V_ANA` (`33 mA` ea) |
| `U3` | 1 | `1 MHz-8 GHz` `70 dB` Log Detector | `LFCSP-16_4x4mm_EP` | Analog Devices | `AD8318ACPZ-R7` | Needs `+5.0V_RF` (`4.5-5.5 V`) |
| `U4` | 1 | Sub-GHz Transceiver (Optional RX-Only) | `VQFN-32_5x5mm_EP` | Texas Instruments | `CC1120RHBR` | TX PA terminated/DNP |
| `U5` | 1 | Rail-to-Rail Op-Amp (`5.5 MHz`) | `SOT-23-5` | Texas Instruments | `OPA376AIDBVR` | `4.50 kHz` Sallen-Key LPF |
| `Q1` | 1 | P-FET `-20 V` (LNA Bias Switch) | `SOT-23` | Diodes Inc. | `DMP2045U-7` | High-side switch |
| `Q2` | 1 | N-FET `60 V` (LNA_EN Driver) | `SOT-23` | onsemi | `2N7002LT1G` | Driven by `PB2` |
| `Y2` | 1 | `32.000 MHz ±10 ppm` Crystal | `Crystal_SMD_3225-4Pin` | Abracon | `ABM8-32.000MHZ-10-D1G-T` | Optional `CC1120` ref clock |
| `L3, L4` | 2 | `390 nH` RF Bias Choke | `L_0603_1608Metric` | Murata | `LQW18ANR39G00D` | `PSA4-5043+` drain bias |
| `L5, L6` | 2 | `22 nH` RF Inductor | `L_0402_1005Metric` | Murata | `LQW15AN22NG00D` | `CC1120` RX balun match |

## MCU, Digital & Power

| Designator | Qty | Value / Description | Package | Manufacturer | MPN | Notes |
| :--- | :---: | :--- | :--- | :--- | :--- | :--- |
| `U6` | 1 | `STM32G431CBT6` (`170 MHz` Cortex-M4F) | `LQFP-48_7x7mm_P0.5mm` | STMicroelectronics | `STM32G431CBT6` | Consider `CBT3` (`125 °C`) |
| `Y1` | 1 | `24.000 MHz ±10 ppm` Crystal | `Crystal_SMD_3225-4Pin` | Abracon | `ABM8G-24.000MHZ-10-D1Y-T` | `PF0/PF1` HSE |
| `U7` | 1 | Single Bus Buffer `3.3 V -> 5.0 V` | `TSSOP-5_SC-70-5` | Nexperia | `74AHCT1G125GW,125` | `PA8` LED level shifter |
| `U8` | 1 | USB 2.0 FS ESD Array | `SOT-23-6` | STMicroelectronics | `USBLC6-2SC6` | `PA11/PA12` & `VBUS` |
| `Q3` | 1 | N-FET `60 V` (Piezo Driver) | `SOT-23` | onsemi | `2N7002LT1G` | `PB14` low-side drive |
| `F1` | 1 | `1.5 A` `33 V` PPTC Polyfuse | `Fuse_1812_4532Metric` | Littelfuse | `1812L150/33DR` | Input fuse |
| `D11` | 1 | `3000 W` TVS (`26 V` / `42.1 V` clamp) | `DO-214AB_SMC` | Littelfuse | `SMDJ26A` | Load dump (alt: `TPSMD26A`) |
| `D12` | 1 | `12 V` Zener (`Q4` Gate Clamp) | `SOT-23` | Nexperia | `BZX84-C12,215` | Reverse-FET gate protection |
| `D13` | 1 | `3.3 V` Zener (`PA2` Sense Clamp) | `SOT-23` | Nexperia | `BZX84-C3V3,215` | `ADC1_IN3` clamp |
| `Q4` | 1 | P-FET `-40 V -30 A` (Reverse Polarity) | `TO-252_DPAK` | Infineon | `IPD50P04P4L-11` | AEC-Q101 |
| `L1` | 1 | `22 µH` `2.0 A` Input EMI Inductor | `Inductor_SMD_6.0x6.0mm` | Wurth Elektronik | `744771122` | Pre-buck EMI filter |
| `U9` | 1 | `65 V` `2 A` `400 kHz` Sync Buck | `HSOIC-8_3.9x4.9mm_EP` | Texas Instruments | `LMR36520ADDAR` | Alt: `LMR36520AQDDARQ1` |
| `L2` | 1 | `15 µH` `3.5 A` Shielded Buck Inductor | `Inductor_SMD_6.5x7.1mm` | Wurth Elektronik | `74437346150` | Main buck inductor |
| `U10` | 1 | Dual `2.5 A` Ideal Diode MUX | `SOT-583_2.1x1.6mm` | Texas Instruments | `LM66200DRLR` | `+5.10V_BUCK` / `+5V_USB` OR |
| `U11` | 1 | `400 mA` `3.3 V` Digital LDO | `SOT-23-5` | Texas Instruments | `TPS73633DBVR` | `+3.3V_DIG` |
| `U12` | 1 | `300 mA` Low-Noise `3.3 V` RF LDO | `SOT-23-5` | Texas Instruments | `TPS7A2033PDBVR` | `+3.3V_ANA` (`7 µVrms`) |
| `U13` | 1 | `3.000 V ±0.2%` Reference | `SOT-23-3` | Texas Instruments | `REF3030AIDBZR` | `+3.0V_VREF` |
| `FB1..FB3` | 3 | `600 Ω @ 100 MHz` Ferrite Bead | `L_0603_1608Metric` | Murata | `BLM18HE601SN1D` / `BLM18AG601SN1D` | Rail isolation |

## Passives Summary

- **Resistors (`38 pcs`):** Standard `0603` 1% (`11.0k` x2, `100k` x3, `24.3k` x1, `10k` x11, `5.1k` x2, `4.7k` x2, `1.0k` x1, `470` x1, `330` x1, `100` x2, `22` x2) plus `0402` thin-film for RF `50 Ω` pads/terminations (`6.19`, `866` x2, `69.8`, `78.7`, `49.9` x2).
- **Capacitors (`38 pcs`):** `AEC-Q200` `10 µF 50 V X7R 1210` (x2) and `100 nF 50 V` (x2) on buck input, `22 µF 10 V X7R` (x2) on `+5.10V_BUCK`, `10 µF 10 V` (x4) on LDOs, `100 nF` (x13) decoupling, and `C0G/NP0` (`18 pF` x4, `100 pF` x5, `1.0 nF` x5, `2.2 nF` x1, `4.7 nF` x1) for RF coupling, crystals, and the Sallen-Key filter.
