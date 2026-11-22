# System Architecture: UK Emergency-Vehicle Passive RF Proximity Alert

## 1. Scope & Compliance Boundary

This system is a **strictly passive RF proximity warning receiver** (similar in principle to Target Blu Eye) designed to alert UK drivers when transmitting emergency vehicles are nearby.

1. **Passive RF Energy & TDMA Envelope Only:** The RF front-end and DSP measure only aggregate RF power (dBm) within the 380-385 MHz passband and its temporal burst envelope.
2. **Zero Demodulation or Decryption:** No $\pi/4$-DQPSK phase/symbol recovery, no TETRA frame/SDS/voice decoding, no TEA2 key extraction, and no IMSI/ISSI tracking.
3. **Zero Active Transmission:** No RF power amplifier, no transmit antenna path, and no active interrogation/jamming. If the optional `CC1120` RSSI helper is populated, its TX pin stays terminated in `49.9 Ω` and firmware never enters TX state.

---

## 2. Grounded UK Emergency-Services RF Context

### 2.1 UK Airwave (TETRA) Spectrum & Timing Structure
UK Police, Ambulance, and Fire & Rescue services currently operate primary mission-critical voice and vehicle telemetry over the **Airwave TETRA** network:

| Parameter | Specification |
| :--- | :--- |
| **Mobile / Vehicle Uplink & DMO Band** | **380.000 – 385.000 MHz** (5.0 MHz passband) |
| **Fixed Base Station Downlink Band** | **390.000 – 395.000 MHz** (10 MHz duplex offset) |
| **Channel Spacing** | **25 kHz** (200 channels across 5 MHz) |
| **Access Method** | **4-slot TDMA** |
| **TDMA Frame Duration** | **56.67 ms** (~**17.647 Hz** frame repetition rate; 18 frames = 1.02 s multiframe) |
| **TDMA Slot Duration** | **14.167 ms** per slot (4 slots/frame) |
| **Typical Mobile TX Power** | Vehicle mobile / gateway: **1–10 W ERP** (`+30` to `+40 dBm`); Handheld: **1–1.8 W** (`+30` to `+32.5 dBm`) |

**Why Detection Works:**
- **Band Exclusivity:** In the UK, `380–385 MHz` is dedicated to public-safety TETRA mobile uplinks and Direct Mode Operation (DMO) / vehicle repeaters.
- **Spatial Separation from Towers:** Fixed cellular-style Airwave base stations transmit continuously on `390–395 MHz`. By aggressively filtering out `390–395 MHz` (`>= 50 dB` rejection) and locking onto `380–385 MHz`, the receiver ignores fixed network towers and responds *only* to nearby mobile/portable radios and DMO vehicle gateways.
- **Deterministic Pulse Signature:** Even when a vehicle radio is only transmitting periodic registration/location bursts, DMO beacons, or active voice calls, its envelope exhibits sharp `14.167 ms` (or multi-slot) pulses repeating at `~17.65 Hz` (`56.67 ms` period), sharply distinguishing emergency-vehicle TETRA emissions from steady CW interference or broadband vehicle ignition noise.

### 2.2 UK Emergency Services Network (ESN) Dual-Running Transition
The UK Home Office is transitioning emergency services from Airwave TETRA to the **Emergency Services Network (ESN)** running over commercial 4G LTE infrastructure (primarily **LTE Band 20 @ 800 MHz**, **Band 3 @ 1800 MHz**, **Band 1 @ 2100 MHz**, and Band 28 @ 700 MHz), with Airwave dual-running currently targeted through **late 2029**.

**Why Passive RF Envelope Detection Works for Airwave TETRA but NOT for ESN LTE:**
1. **Shared Commercial Spectrum:** ESN uses the exact same commercial LTE uplink bands (`B20/B3/B1`) as tens of millions of civilian smartphones, sat-navs, and connected cars. Detecting RF energy at 800/1800/2100 MHz cannot distinguish a police vehicle from a passenger's phone in the adjacent lane.
2. **Non-Distinctive Envelope Structure:** Unlike TETRA's fixed `14.167 ms` TDMA slots in a dedicated 5 MHz band, LTE uses dynamic SC-FDMA Resource Block (`180 kHz`) scheduling on `1 ms` TTIs across `10–20 MHz` carriers, indistinguishable at the RF envelope level from civilian streaming or background data.
3. **Technical & Legal Impossibility of Subscriber Inspection:** Separating ESN traffic from civilian LTE traffic would require decoding encrypted RRC/NAS signaling or inspecting PLMN/IMSI/QCI identifiers, which is both cryptographically infeasible without carrier/network keys and illegal under UK communications legislation.

Consequently, this hardware focuses **exclusively** on the **380–385 MHz Airwave TETRA mobile/DMO band**, providing reliable detection throughout the Airwave dual-running period.

---

## 3. System Block Diagram

```mermaid
flowchart LR
    ANT["50-Ohm Whip / Dash Antenna (382.5 MHz)"] --> SMA["SMA Edge-Launch J1"]
    SMA --> ESD["ESD TVS + 100pF DC Block (-0.3 dB)"]
    ESD --> SAW1["SAW1: 380-385 MHz BPF (-2.5 dB)"]
    SAW1 --> LNA1["LNA1: Low-NF High-IP3 (+19 dB, NF 0.9 dB)"]
    LNA1 --> SAW2["SAW2: 380-385 MHz BPF (-2.5 dB)"]
    SAW2 --> TAP["-10 dB Resistive Tap (Optional)"]
    SAW2 --> LNA2["LNA2: Gain Stage (+19 dB)"]
    LNA2 --> LPF["Harmonic LPF / Pad (-1.0 dB)"]
    LPF --> DET["AD8318 Fast Log Detector (-65..+5 dBm)"]
    DET --> VLPF["Video LPF (fc ~ 4.5 kHz) + OpAmp Buffer"]
    VLPF --> ADC["STM32G431CBT6 ADC1_IN1 (20.0 kHz DMA)"]
    TAP -.-> CC["Optional CC1120 RX-Only RSSI Scanner"]
    CC -.-> SPI["SPI1 (PA4..PA7) + PB0"]
    SPI -.-> ADC
    ADC --> DSP["TDMA Envelope DSP (14.17 ms / 17.65 Hz)"]
    DSP --> LED["8x SK6812-MINI RGB Bar (TIM1_CH1 DMA)"]
    DSP --> OLED["0.96in I2C OLED (I2C1 PB6/PB7)"]
    DSP --> BZZ["12mm Piezo Buzzer (TIM15_CH1 PB14)"]
    BTN["Mute / Sensitivity Button (PC13 EXTI)"] --> DSP
    PWR["12V Automotive (J3) / 5V USB-C (J2)"] --> REG["Protection + 5V Buck + 3.3V_DIG + 3.3V_ANA LDOs"]
```

---

## 4. RF Signal Chain & Link Budget

### 4.1 Design Objectives
- **Passband:** `380.0 – 385.0 MHz` (`f_c = 382.5 MHz`, `BW = 5.0 MHz`).
- **Adjacent-Band Rejection:** `>= 50 dB` at `390–395 MHz` (Airwave base-station downlink sits only 5 MHz above the passband upper edge).
- **Out-of-Band Rejection:** `>= 70 dB` across FM broadcast (`88–108 MHz`), DAB (`174–240 MHz`), LTE Band 20/8/3/1 (`791–2170 MHz`), and Wi-Fi/BLE (`2.4 GHz`).
- **Noise Floor Matching:** Cascade gain must elevate the `5 MHz` thermal noise floor to just below the `AD8318` bottom-end threshold (`~ -65 dBm`) so sensitivity is thermal-noise-limited rather than detector-floor-limited.

### 4.2 Stage-by-Stage Link Budget (382.5 MHz Nominal)

| Stage | Component Class / Example | Gain / Loss | Noise Figure | Cumulative Gain | Output Power @ `-95 dBm` In | Output Power @ `-30 dBm` In |
| :--- | :--- | :---: | :---: | :---: | :---: | :---: |
| **1. Input + ESD** | SMA + `ESD112` (<0.3 pF) + `100 pF` C0G | `-0.3 dB` | `0.3 dB` | `-0.3 dB` | `-95.3 dBm` | `-30.3 dBm` |
| **2. Pre-Select SAW1** | `382.5 MHz` 5 MHz SAW (e.g. `AM382S838`) | `-2.5 dB` | `2.5 dB` | `-2.8 dB` | `-97.8 dBm` | `-32.8 dBm` |
| **3. LNA1** | Low-NF High-IP3 LNA (e.g. `QPL9547` / `PSA4-5043+`) | `+19.0 dB` | `0.9 dB` | `+16.2 dB` | `-78.8 dBm` | `-13.8 dBm` |
| **4. Inter-Stage SAW2** | `382.5 MHz` 5 MHz SAW (`AM382S838`) | `-2.5 dB` | `2.5 dB` | `+13.7 dB` | `-81.3 dBm` | `-16.3 dBm` |
| **5. LNA2** | Gain Block / LNA (`PSA4-5043+` / `PGA-103+`) | `+19.0 dB` | `1.5 dB` | `+32.7 dB` | `-62.3 dBm` | `+2.7 dBm` |
| **6. Harmonic LPF / Pad** | 500 MHz LPF + `1 dB` resistive pad (matching) | `-1.0 dB` | `1.0 dB` | **`+31.7 dB`** | **`-63.3 dBm`** | **`+1.7 dBm`** |
| **7. Log Detector** | `AD8318` (`-65` to `+5 dBm` linear range) | N/A | N/A | N/A | Detects cleanly (`~2.06 V`) | Linear near top (`~0.46 V`) |

### 4.3 Noise Floor, Sensitivity & Range Estimate
- **5 MHz Thermal Noise Floor:** $N_0 = -174\text{ dBm/Hz} + 10\log_{10}(5\times 10^6) = -107.0\text{ dBm}$.
- **System Noise Figure ($NF_{\text{sys}}$):** Dominated by Stage 1 + Stage 2 losses (`2.8 dB`) + LNA1 NF (`0.9 dB`) $\approx \mathbf{3.8\text{ dB}}$.
- **Input-Referred Noise Power:** $-107.0 + 3.8 = \mathbf{-103.2\text{ dBm}}$.
- **Noise Power at AD8318 Input:** $-103.2 + 31.7 = \mathbf{-71.5\text{ dBm}}$ (cleanly ~`6.5 dB` below AD8318's `-65 dBm` floor, avoiding noise compression while maximizing dynamic range).
- **Minimum Detectable Signal (MDS, 6 dB SNR + TDMA integration gain):** **`~ -95 dBm`** at SMA input.
- **Estimated Real-World Proximity Range (3 W / +34.8 dBm to 10 W / +40 dBm Vehicle TX, 0 dBi Receive Antenna):**
  - **200 m (Line-of-Sight):** FSPL = `70.1 dB` $\rightarrow$ `-35 to -30 dBm` RX (Bar 7–8/8, High Alert).
  - **500 m (Suburban + 18 dB clutter):** Path loss ~ `96 dB` $\rightarrow$ `-61 to -56 dBm` RX (Bar 4–5/8, Medium Alert).
  - **1,000 m (Suburban + 22 dB clutter):** Path loss ~ `106 dB` $\rightarrow$ `-71 to -66 dBm` RX (Bar 1–2/8, Early Warning).
- **Close-Range Overload Behavior (< 25 m):** Above `-27 dBm` at the SMA input, `LNA2` (`OIP3 > +30 dBm`, `OP1dB ~ +19 dBm`) compresses gracefully while `AD8318` saturates monotonically at max alert level (`8/8` LEDs) without damaging the detector (`AD8318` max input `+12 dBm`, `LNA2` saturates at `~ +19 dBm` -> optionally add a `1–2 dB` pad or PIN limiter if > `+10 dBm` sustained at AD8318 is possible).

### 4.4 Video Bandwidth & Anti-Aliasing
- `AD8318` `VOUT` is filtered via `CLPF` + RC anti-aliasing filter set to **$f_{-3\text{dB}} \approx 4.5\text{ kHz}$** (well below Nyquist `10.0 kHz` for `20.0 kHz` ADC sampling).
- A `4.5 kHz` corner passes `14.167 ms` TDMA slots and `~0.5 ms` TETRA power-ramp edges without smearing, while suppressing out-of-band video noise and preventing aliasing into the `17.65 Hz` TDMA correlation band.

### 4.5 Optional Secondary Channel Scanner (`CC1120`)
- Fed via a `-10 dB` resistive tap after `SAW2` (cumulative gain `+6 dB`, noise figure still thermal-dominated; `CC1120` narrowband `25 kHz` sensitivity `~ -115 dBm`).
- Firmware sweeps `25 kHz` channels across `380–385 MHz` reading **only** the `RSSI` register (`RX_FIFO` never read, demodulator ignored, `PA` disabled).
- Used as a secondary confidence discriminator: confirms energy occupies narrow `25 kHz` TETRA channels rather than a `5 MHz`-wide in-band jammer or switching-supply harmonic.

---

## 5. Embedded Processing & DSP Pipeline (`STM32G431CBT6`)

The **STM32G431CBT6** (170 MHz Cortex-M4F, zero Wi-Fi/BLE radios) executes a deterministic, interrupt/DMA-driven signal processing pipeline:

1. **Deterministic Sampling (`20.000 kHz`):**
   - `TIM2_TRGO` triggers `ADC1_IN1` (`PA0`) every `50.0 µs` into a ping-pong `DMA1` buffer (`512` samples = `25.6 ms` per half-buffer, or `2048` samples = `102.4 ms` window).
2. **Calibration & Baseline Tracking:**
   - Converts ADC counts $\rightarrow$ input-referred `dBm` using `AD8318` slope (`~ -24.5 mV/dB`, calibrated via `VTEMP` on `PA1`).
   - Slow percentile/median tracker (`~1.0 s` window) estimates the instantaneous background RF noise floor (`NF_est`), making the detector immune to slow thermal drift or weak steady CW carriers.
3. **TDMA Burst-Envelope Extraction:**
   - **Pulse Segmentation:** Identifies rising/falling transitions exceeding `NF_est + Threshold` (thresholds selectable via button: *Highway / Urban / Low*).
   - **Slot Width Filter:** Measures burst duration; valid TETRA single/multi-slot bursts fall within **`12.5 – 16.0 ms`** (1 slot), **`26.5 – 30.0 ms`** (2 slots), etc., rejecting sub-millisecond automotive ignition spikes (`< 2 ms`) and continuous carriers (`> 60 ms` unmodulated DC).
   - **Frame Periodicity Score (`~17.65 Hz`):** Computes sliding autocorrelation / Goertzel energy at **`17.647 Hz`** (`56.67 ms` lag = `1133` samples @ `20 kHz`) and `35.29 Hz` (`28.33 ms` lag) over a `0.5 s` window.
4. **Threat Level Mapping & Hysteresis:**
   - Combines **Peak Burst Power (dBm)** + **TDMA Confidence Score** into `AlertLevel = 0..8` with asymmetric attack/decay hysteresis (`~150 ms` attack, `~2.5 s` hold/decay) so alerts do not flicker between sporadic vehicle transmissions.
5. **HMI Output:**
   - **LED Bar (`8× SK6812-MINI`):** `0` (off/dim green heartbeat) $\rightarrow$ `1–3` (Amber, distant) $\rightarrow$ `4–6` (Orange-Red, approaching) $\rightarrow$ `7–8` (Flashing Red, immediate proximity).
   - **Piezo Buzzer (`TIM15_CH1` @ `2.7 kHz`):** Pitch/cadence escalates with `AlertLevel`; silenced for current event (or `30 s`) by short button press.
   - **0.96" OLED (`128×64`):** Displays numeric signal strength bar, sensitivity mode (`HIGHWAY` / `URBAN` / `LOW`), mute status, and `12 V` rail status.

---

## 6. Power & Automotive EMC Architecture

- **Automotive Input (`J3`, `12 V` nominal, `9–16 V` continuous):**
  - `1.5 A` resettable PPTC polyfuse $\rightarrow$ Ideal-diode / P-FET reverse-polarity protection $\rightarrow$ `SMBJ24A` / `SMDJ26A` TVS (survives ISO 7637-2 load dump pulses up to `40 V`) $\rightarrow$ Differential/Common-mode LC EMI filter.
- **Power Tree:**
  - `12 V` $\rightarrow$ Fixed-frequency synchronous Buck (`~2.1 MHz` or `400 kHz`, spread-spectrum disabled or chosen so harmonics avoid `382.5 MHz` / low-pass filtered) $\rightarrow$ **`+5.0 V_SYS`** (`8×` RGB LEDs draw up to `~400 mA` peak).
  - `USB-C VBUS` (`5.0 V`) $\rightarrow$ Schottky OR-ing diode into `+5.0 V_SYS` (allows bench firmware flashing, OLED/LED testing, and USB telemetry without `12 V` input; `12 V` buck takes priority when connected).
  - `+5.0 V_SYS` $\rightarrow$ **`+3.3 V_DIG`** LDO (`500 mA`) for `STM32G431`, OLED, buzzer driver.
  - `+5.0 V_SYS` $\rightarrow$ Ultra-Low-Noise RF LDO (`TPS7A2033` / `LP5907-3.3`, `< 10 µVrms`, `PSRR > 70 dB`) $\rightarrow$ **`+3.3 V_ANA`** dedicated strictly to `LNA1`, `LNA2`, `AD8318`, `CC1120`, and `VDDA`/`VREF+` (via ferrite beads).
- **EMI Partitioning:**
  - RF front-end (`SAW1 → LNA1 → SAW2 → LNA2 → AD8318`) enclosed under a grounded `30 × 15 × 3.5 mm` **SMT RF shield can** on Top L1 with dense ground via fence (`<= 2.5 mm` pitch).
  - Switching buck converter and `STM32G431` placed on Bottom L4 beneath the digital/HMI half (`X > 35 mm`) to maximize spatial isolation from the `SMA` input (`X = 0`).
