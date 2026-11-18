# Hardware Design Notes

Reference: [README.md](./README.md) | [ARCHITECTURE.md](../docs/ARCHITECTURE.md) | [RF_LINK_BUDGET.py](./RF_LINK_BUDGET.py) | [BOM.md](./BOM.md) | [BOM.csv](./BOM.csv)  
KiCad files: [rf_alert_device.kicad_sch](./kicad/rf_alert_device.kicad_sch), [floorplan_wip/rf_alert_device.kicad_pcb](./kicad/floorplan_wip/rf_alert_device.kicad_pcb)

## 1. Design Boundaries & Datasheet Fixes

1. **Passive Envelope & RSSI Only:** There is no RF transmitter, power amplifier path, or I/Q demodulator. The chain measures `380.0-385.0 MHz` passband power with an `AD8318` log detector and optionally polls `25 kHz` channel RSSI via a receive-only `CC1120` tap.
2. **`AD8318` Supply Rail (`+5.0V_RF`):** Per the Analog Devices `AD8318` datasheet, `VPSI`/`VPSO` need **`4.5 V - 5.5 V`** (`5.0 V` nominal, `68 mA` typ) and will not run off `+3.3V_ANA`. `AD8318` therefore runs from a Pi-filtered **`+5.0V_RF`** rail off `+5.0V_SYS` via `FB1` (`600 Ω @ 100 MHz`) and `10 µF + 100 nF + 1 nF` decoupling, while `LNA1`, `LNA2`, `CC1120`, and `VDDA` stay on `+3.3V_ANA` (`TPS7A2033`). `AD8318 ENBL` has a `1.7 V` `VIH`, so `3.3 V` GPIO `PB10` drives it directly.
3. **RF Shield Can (`SH1` vs. `BMI-S-203`):** The Top `L1` RF corridor between `BZ1` (`Y_max = 26.5 mm`) and `D1..D8` (`Y_min = 46.2 mm`) is `16.0 mm` tall. A catalog Laird **`BMI-S-203`** (`26.21 x 26.21 x 5.08 mm`) is square and collides with both, so `SH1` uses a **`32.0 x 15.0 x 3.5 mm`** rectangular shield perimeter (`X = 3.0..35.0 mm, Y = 28.0..43.0 mm`) with `8x Harwin S1711-46R` clips and a folded nickel-silver can.
4. **`U6` (`STM32G431CBT6`) LQFP-48 Pinout:** Pins `1-48` in `rf_alert_device.kicad_sch` and `floorplan_wip/rf_alert_device.kicad_pcb` match ST datasheet `DS12589` (`19=VSSA`, `20=VREF+`, `21=VDDA`, `23=VSS`, `24=VDD`, `46=PB9`, `47=VSS`, `48=VDD`). Note that `rf_alert_device.kicad_sch` still uses a simplified single-box symbol rather than KiCad's multi-unit library symbol and needs wires drawn before netlist export.

---

## 2. Schematic Block & Subcircuit Engineering

### 2.1 RF Front-End (`J1 → ESD → SAW1 → LNA1 → SAW2 → LNA2 → LFCN-400+ → AD8318`)

```text
J1 (SMA) ─[C9a 100pF]─┬─[FL1 AM382S838]─[C9b 100pF]─[U1 PSA4-5043+]─[C9c 100pF]─[FL2 AM382S838]─┬─[C9d 100pF]─[U2 PSA4-5043+]─[C9e 100pF]─[FL3 LFCN-400+]─[1dB Pad]─[U3 AD8318]
                      │                                                                         │
                   [D10 ESD112]                                                          [-10dB Tap: R31/R32]─> [Optional U4 CC1120 RX]
```

1. **Input & ESD Protection (`J1`, `D10`, `C9a`):**
   - `J1` (`TE 5-1814400-1`, edge-launch `50 Ω` SMA) launches directly onto a `50 Ω` GCPW microstrip on `L1`.
   - `D10` (`Infineon ESD112B102ELE6327XTMA1`, `0.2 pF` junction capacitance, `±25 kV` IEC 61000-4-2) shunts antenna static discharge directly to the `L1/L2` RF ground plane with negligible insertion loss (`< 0.1 dB` at `382.5 MHz`).
   - `C9a` (`100 pF` C0G `0402`, $X_C = 4.16\;\Omega$ at `382.5 MHz`) DC-blocks the antenna port from `FL1`.
2. **Dual-SAW Pre-Selection & Airwave Downlink Rejection (`FL1`, `FL2`):**
   - Two cascaded `382.5 MHz` (`5 MHz` passband: `380.0–385.0 MHz`) SAW bandpass filters (`Anatech AM382S838`, `-2.5 dB` typ insertion loss each) bracket `LNA1`.
   - Putting `FL1` ahead of `LNA1` prevents high-power nearby Airwave base-station downlinks (`390–395 MHz`), FM/DAB, and cellular LTE signals (`800/1800/2100 MHz`) from intermodulating inside `LNA1`.
   - Cascading `FL1 + FL2` yields **`~56.3 dB`** total rejection across `390–395 MHz` (exceeding the `>= 50 dB` contract requirement) and **`> 125 dB`** theoretical stopband suppression across `800–2100 MHz` (PCB shield-can isolation limits practical board-level rejection to `> 75–85 dB`, comfortably exceeding `>= 70 dB`).
3. **Low-Noise Amplifiers & Bias Switching (`U1`, `U2`, `L3`, `L4`, `Q1`, `Q2`):**
   - Both `LNA1` (`U1`) and `LNA2` (`U2`) use Mini-Circuits `PSA4-5043+` (`SOT-343`, `+18.8 dB` gain, `0.85 dB` NF, `+32.5 dBm` OIP3 at `382.5 MHz` when biased at `3.3 V`, `33 mA` each).
   - Drain bias is fed to Pin 1 (`RF-OUT & DC-IN`) via `390 nH` high-Q bias chokes (`L3`, `L4`, `Murata LQW18ANR39G00D`, `SRF > 900 MHz`), bypassed by `1.0 nF` C0G + `100 nF` X7R right at the cold end of each choke.
   - `Q1` (`DMP2045U-7` P-FET) and `Q2` (`2N7002` N-FET) implement an active-high bias switch controlled by `STM32 PB2` (`RF_LNA_EN`, `10 kΩ` pull-down `R23`). Firmware can toggle `LNA1+LNA2` off during startup self-test to measure detector thermal baseline.
4. **Harmonic LPF & Matching Pad (`FL3`, `R29`, `R30`):**
   - `FL3` (`Mini-Circuits LFCN-400+`, LTCC `DC–400 MHz` LPF, `FV1206`) suppresses `2f_0` (`765 MHz`) and `3f_0` (`1147.5 MHz`) LNA harmonics before the wideband (`1 MHz–8 GHz`) `AD8318` detector, ensuring high-frequency spurs cannot false-trigger `AD8318`.
   - A `1 dB` `50 Ω` Pi attenuator (`R29 = 6.19 Ω` series, `R30 = 866 Ω` shunt ×2) stabilizes inter-stage return loss between `FL3` and `AD8318`.
5. **Cascade Link Budget Summary (Verified via `RF_LINK_BUDGET.py`):**
   - **Total RF Chain Gain (`SMA → AD8318`):** **`+30.90 dB`**
   - **Friis Cascade Noise Figure:** **`3.70 dB`**
   - **Input-Referred Noise Power (`5 MHz` BW):** **`-103.31 dBm`**
   - **Noise Floor at `AD8318` Input:** **`-72.41 dBm`** (`7.41 dB` below `AD8318` `-65 dBm` threshold)
   - **Target MDS (`6 dB` SNR + TDMA Integration):** **`-95.0 dBm`** at `J1` (`-64.10 dBm` at `AD8318`)

> [!IMPORTANT]
> **Datasheet Verification Note (`FL1` / `FL2` SAW Filters):** Before PCB release and component ordering, confirm exact stock availability, package pinout (ground vs. I/O pad rotation on `3.8 × 3.8 mm` 6-pin ceramic packages), and `S21` skirt attenuation at `390.0 MHz` for `Anatech AM382S838` (or equivalent Tai-Saw / Golledge / TDK `382.5 MHz` `5 MHz`-BW TETRA SAW filter). If a `3.0 × 3.0 mm` alternative (e.g., Tai-Saw `TA*` series) is substituted, update the `FL1`/`FL2` footprint and matching shunt inductors if required by the supplier datasheet.

### 2.2 Optional `CC1120` RX-Only Narrowband Scanner (`U4`)

- **Tap Topology:** After `FL2` (`SAW2`, cumulative gain `+13.50 dB`), a `-10 dB` resistive tap (`R31 = 69.8 Ω` series, `R32 = 78.7 Ω` shunt) feeds `U4` (`CC1120RHBR`, `VQFN-32`) at **`+3.50 dB`** net gain, introducing `< 0.5 dB` insertion loss on the main `LNA2` path.
- **Discrete Balun & RX-Only Setup:** `L5`/`L6` (`22 nH`) and `C9` (`100 pF`) form a differential `382.5 MHz` RX match into `CC1120 RF_P / RF_N`. The `CC1120` `PA` / TX path is **physically terminated in `49.9 Ω` (`R34`, or left DNP)** with zero path to any antenna, and firmware operates `CC1120` strictly in RX-strobe RSSI register polling mode (`RX_FIFO` unread).
- **MCU Interface:** `SPI1` (`PA4` `CS_N`, `PA5` `SCK`, `PA6` `MISO`, `PA7` `MOSI`), `PB0` (`GPIO0` carrier-sense EXTI), and `PB1` (`RESET_N`), clocked by `Y2` (`32.000 MHz` crystal).

### 2.3 `AD8318` Log Detector & `4.50 kHz` Sallen-Key Video Filter (`U3`, `U5`)

1. **`AD8318` Configuration (`U3`, Measurement Mode):**
   - `VOUT` (Pin 6) is shorted directly to `VSET` (Pin 7) for logarithmic measurement mode.
   - `INHI` (Pin 14) is AC-coupled (`100 pF`) and terminated to `50 Ω` via `R33` (`49.9 Ω` `0402` close to Pin 14); `INLO` (Pin 15) is AC-coupled to `CMIP` ground via `1.0 nF` C0G (`C10`).
   - `CLPF` (Pin 5) connects to `1.0 nF` C0G to ground, setting internal video loop bandwidth well above `4.5 kHz` (`~500 kHz` internal detector bandwidth so fast TDMA ramp edges are preserved before the precision active filter).
   - `TEMP` (Pin 13) routes directly to `PA1` (`ADC2_IN2`) for `~2 mV/°C` thermal slope compensation in firmware.
   - `ENBL` (Pin 16) is driven by `PB10` (`RF_DET_EN`) with `10 kΩ` pull-down `R25`.
2. **`4.50 kHz` Active Sallen-Key Anti-Aliasing Filter (`U5`, `OPA376AIDBVR`):**
   - `U5` is powered from the precision `+3.0V_VREF` rail (`REF3030`) so its output can never exceed `STM32 VREF+` (`3.000 V`) even under fault conditions.
   - Unity-gain Sallen-Key topology (`VOUT` tied to `-IN`):
     - `R10 = R11 = 11.0 kΩ` (`1%`), `C11 = 2.2 nF` C0G (shunt at `+IN` to `GNDA`), `C12 = 4.7 nF` C0G (feedback from `U5 OUT` to `R10/R11` junction).
     - Exact cutoff: $f_c = \frac{1}{2\pi \cdot 11.0\text{ k}\Omega \cdot \sqrt{2.2\text{ nF} \cdot 4.7\text{ nF}}} = \mathbf{4499.5\text{ Hz}}$, $Q = \mathbf{0.731}$ (near-Butterworth maximally flat response, `< 2%` error vs. `4.5 kHz` contract target, `> 13 dB` attenuation at `10.0 kHz` Nyquist for `20.0 kHz` ADC sampling).
   - Output connects through `R12 = 100 Ω` + `C13 = 1.0 nF` C0G charge-bucket filter into `PA0` (`ADC1_IN1`).
   - **Dynamic Range Mapping (`VREF+ = 3.000 V`, 12-bit):** `-95 dBm` SMA (`-64.1 dBm` at `AD8318`) = `2.078 V` (`2836` counts); `-35 dBm` SMA (`-4.1 dBm` at `AD8318`) = `0.608 V` (`830` counts); slope = `-24.5 mV/dB` (`-33.44` counts/dB).

### 2.4 Automotive Power & ISO 7637-2 Protection (`J3`, `J2`, `U9..U13`)

1. **Automotive `12V / 24V` Front-End (`J3 → F1 → D11 → Q4 → L1`):**
   - `J3` (`Molex 43650-0200`) enters through `F1` (`1.5 A` `33 V` PPTC polyfuse) into `D11` (`Littelfuse SMDJ26A`, `3000 W` `DO-214AB` TVS, `V_RWM = 26.0 V`, `V_C = 42.1 V` max; optional `AEC-Q101` `TPSMD26A`). `V_RWM = 26.0 V` supports both `12 V` (`9–16 V`) and `24 V` jump-start / `24 V` commercial vehicle systems without false clamping, while clamping ISO 7637-2 Pulse 5b load-dump transients below `42.1 V`.
   - `Q4` (`Infineon IPD50P04P4L-11`, `-40 V`, `11 mΩ`, `AEC-Q101`) provides lossless reverse-polarity protection, with `D12` (`12 V` Zener) and `R9` (`100 kΩ`) protecting `Q4` `V_GS`.
   - `L1` (`22 µH` `2.0 A`) + `2× 10 µF 50 V X7R AEC-Q200` (`C1`) suppress conducted switching noise back onto the vehicle harness.
2. **Synchronous Buck (`U9`, `LMR36520ADDAR`):**
   - Rated **`4.2 V – 65 V`** operating input (`70 V` transient), effortlessly surviving a `42.1 V` clamped load dump with `> 22 V` headroom.
   - Fixed **`400 kHz`** switching frequency (harmonics decay rapidly well below `382.5 MHz`; far cleaner than variable-PFM converters at RF).
   - Feedback `R7 = 100 kΩ`, `R8 = 24.3 kΩ` sets `+5.115 V` (`+5.10V_BUCK`) so the automotive rail always takes priority over `+5V_USB` in the power MUX.
3. **USB-C & Dual Ideal Diode OR-ing (`J2`, `U8`, `U10`):**
   - `J2` (`USB4105-GF-A`) includes mandatory `5.1 kΩ ±1%` pull-downs (`R1`, `R2`) on `CC1` and `CC2` for `5 V` host/charger negotiation, plus `U8` (`USBLC6-2SC6`) ESD protection on `D+/D-` (`22 Ω` series `R3/R4` to `PA11/PA12`) and `VBUS`.
   - `U10` (`TI LM66200DRLR`, `2.5 A`, `40 mΩ`) automatically selects the higher rail (`+5.10V_BUCK` vs. `+5V_USB`) into **`+5.0V_SYS`** with only `~20 mV` drop.
4. **Regulated Analog, Digital & Reference Rails (`U11`, `U12`, `U13`):**
   - **`+3.3V_DIG`** (`U11`, `TPS73633DBVR`, `400 mA`): Powers `STM32 VDD`, `DISP1`, `SW1`, `D9`.
   - **`+3.3V_ANA`** (`U12`, `TPS7A2033PDBVR`, `300 mA`, `7 µVrms`, `95 dB PSRR @ 1 kHz`): Dedicated strictly to `LNA1`, `LNA2`, `CC1120`, and `STM32 VDDA` (via `FB2`).
   - **`+3.0V_VREF`** (`U13`, `REF3030AIDBZR`, `±0.2%`): Powers `STM32 VREF+` and `U5` (`OPA376`).
   - **`+5.0V_RF`**: Pi-filtered (`FB1` + `10 µF + 100 nF + 1 nF`) from `+5.0V_SYS` for `U3` (`AD8318`).
5. **`VIN_12V_SENSE` (`PA2`):** `R5 = 100 kΩ` / `R6 = 10 kΩ` (`11:1` divider) + `D13` (`3.3 V` Zener clamp) maps `0–33 V` to `0–3.0 V` at `ADC1_IN3`.

### 2.5 MCU & HMI Drivers (`U6`, `Y1`, `U7`, `D1..D8`, `Q3`, `BZ1`, `DISP1`, `SW1`)

- **Clocking & Decoupling (`U6`, `STM32G431CBT6` LQFP-48):** `Y1` (`24.000 MHz ±10 ppm`, `CL = 10 pF`) on `PF0/PF1` with `18 pF` C0G load caps (`C7`) drives the internal PLL to `170.000 MHz` SYSCLK and `48.000 MHz` USB FS. Every `VDD/VSS` pair has a local `100 nF` X7R capacitor, and `VDDA` / `VREF+` each have `1.0 µF + 100 nF` decoupling to `VSSA` (pin numbers per ST datasheet `DS12589`).
- **LED Bar Level Shifter (`U7`, `74AHCT1G125GW`):** `PA8` (`TIM1_CH1` `800 kHz` NZR DMA) feeds `U7` (`VCC = +5.0V_SYS`, `OE#` tied to `GND`). Because `AHCT` TTL input threshold is `VIH >= 2.0 V`, `3.3 V` CMOS from `PA8` shifts cleanly to full `5.0 V` swing through `R17 = 330 Ω` into `D1..D8` (`SK6812-MINI-E`).
- **Piezo Buzzer Driver (`Q3`, `BZ1`):** `PB14` (`TIM15_CH1` at `2.7 kHz`) drives `Q3` (`2N7002`) via `R18 = 100 Ω` (`R19 = 10 kΩ` pull-down). `R20 = 1.0 kΩ` sits directly in parallel across `BZ1` (`PS1240P02BT`, connected to `+5.0V_SYS`) to discharge piezo capacitance on each half-cycle for clean `2.7 kHz` acoustic output.
- **I2C OLED (`DISP1`):** `PB6` (`I2C1_SCL`) and `PB7` (`I2C1_SDA`) use `R13/R14 = 4.7 kΩ` pull-ups to `+3.3V_DIG`. Note: `STM32G431` `PB6` shares `UCPD1_CC1` dead-battery pull-down (`~5.1 kΩ` to `GND`) at reset; firmware MUST set `PWR->CR3 |= PWR_CR3_UCPD1_DBDIS` at startup before initializing `I2C1`.
- **Mute / Sensitivity Button (`SW1`):** `PC13` (`EXTI13`) pulled up to `+3.3V_DIG` via `R15 = 10 kΩ` with `100 nF` hardware debounce capacitor.

---

## 3. 4-Layer PCB Stackup & RF Layout Rules (`JLC04161H-7628`)

### 3.1 Layer Stackup (`1.60 mm` Total Thickness, ENIG Finish)

| Layer | Function | Copper Weight | Dielectric Below / Material | Thickness |
| :---: | :--- | :---: | :--- | :---: |
| **`L1` (Top)** | **RF GCPW, Shield Can (`SH1`), HMI (`D1..D8`, `BZ1`, `DISP1`, `SW1`), Edge Connectors (`J1..J3`)** | `1 oz` (`35 µm`) | `7628` Prepreg (`εr = 4.4`) | `0.2104 mm` (`8.28 mil`) |
| **`L2` (Inner 1)** | **Continuous Solid Reference Ground Plane (`GND`)**, zero splits under RF or USB | `0.5 oz` (`17.5 µm`) | FR4 Core (`εr = 4.6`) | `1.065 mm` |
| **`L3` (Inner 2)** | **Split Power Planes (`+5.0V_SYS`, `+3.3V_DIG`, `+3.3V_ANA`, `+5.0V_RF`)** + Analog/Low-Speed Routing | `0.5 oz` (`17.5 µm`) | `7628` Prepreg (`εr = 4.4`) | `0.2104 mm` (`8.28 mil`) |
| **`L4` (Bottom)** | **MCU (`U6`), Automotive Buck (`U9`), LDOs (`U11..U13`), SWD/UART Test Pads (`J4`)** | `1 oz` (`35 µm`) | N/A | N/A |

### 3.2 `50 Ω` Grounded Coplanar Waveguide (GCPW) Geometry (`382.5 MHz`)

For `L1` referenced to `L2` (`H = 0.2104 mm`, `εr = 4.4`, finished `L1` Cu `t = 0.035 mm`, with solder mask `εr_mask ≈ 3.8`, thickness `~0.020 mm`):
- **RF Trace Width (`W`):** **`0.29 mm`** (`11.4 mil`)
- **Coplanar Ground Gap (`S`):** **`0.20 mm`** (`7.9 mil`) on both sides of the RF trace
- **Resulting Characteristic Impedance ($Z_0$):** **`50.0 Ω ± 3%`** (verify with JLCPCB `JLC04161H-7628` impedance calculator with *"with solder mask"* checked prior to Gerber export; optionally pull back solder mask over the `L1` RF microstrip if zero dielectric loss is desired).
- **USB `D+/D-` (`90 Ω` Differential):** Route on `L1` or `L4` referenced to `L2`/`L3` GND (`W = 0.20 mm`, `Gap = 0.16 mm` on `0.2104 mm` prepreg gives `~90 Ω` differential).

### 3.3 Shielding, Via Fences & Star Analog Ground Return

1. **Ground Via Fence:** Stitch both coplanar ground edges along the entire `J1 → FL1 → U1 → FL2 → U2 → FL3 → U3` path with `0.30 mm` drill / `0.60 mm` pad vias spaced at **`<= 1.50 mm`** pitch (`< λ/500` at `382.5 MHz`).
2. **Shield Can Perimeter (`SH1`):** Surround the RF zone (`X = 3.0..35.0 mm, Y = 28.0..43.0 mm`) with a continuous exposed copper ground ring and `1.50 mm` pitch via fence tying `L1`, `L2`, and `L4` GND together. Do **not** route any digital (`SPI`, `I2C`, `PWM`) or switching (`Buck`) traces inside `L1..L4` under the RF shield zone (`X < 36 mm, Y > 27 mm`).
3. **Star / Partitioned Analog Return (`GNDA`):** Keep `U3` (`AD8318`), `U5` (`OPA376`), `U12` (`TPS7A2033`), `U13` (`REF3030`), and `STM32 VSSA` referenced to a quiet `L2` analog sub-region (`X = 25..48 mm, Y = 28..45 mm`) joined to the main digital/power `L2` GND plane at a single low-inductance bridge directly beneath `U12` / `U3` return pins, preventing `800 kHz` LED current spikes and `400 kHz` buck return currents from modulating the `AD8318` mV-level `VOUT` signal.
4. **Thermal & Switching Loop Rules:** Keep `U9` (`LMR36520`) input capacitor `C1` (`10 µF 50 V`) and `L2` (`15 µH`) on `L4` in the `X > 55 mm, Y > 25 mm` corner with tight `< 4 mm²` hot-loop area and thermal vias under `U9` exposed pad to `L2`/`L3` copper.
