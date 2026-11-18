# Hardware & Pinout Reference

Board outline, connector coordinates, STM32G431CBT6 pin mapping, and power rails shared between the KiCad layout, mechanical CAD, and firmware.

## Board Dimensions & Mechanical Coordinates

Origin `(0, 0, 0)` is the bottom-left corner on the top copper (`L1`) face (`+X` right, `+Y` back, `+Z` up).

- **PCB size:** `85.0 x 55.0 x 1.6 mm`, `2.0 mm` corner radius, 4-layer FR4 (`JLC04161H-7628`, ENIG).
- **M2.5 mounting holes (`Ø 2.70 mm` plated, `Ø 5.50 mm` GND pad):** `(4.0, 4.0)`, `(81.0, 4.0)`, `(4.0, 51.0)`, `(81.0, 51.0)` mm.
- **RF shield zone (`SH1`):** Top `L1`, `X = 3.0..35.0 mm`, `Y = 28.0..43.0 mm`, `3.5 mm` height (`8x` Harwin `S1711-46R` clips).
- **Connectors and HMI (`X, Y` mm):**
  - `J1` SMA edge-launch (`50 Ω`): `(0.0, 27.5)` on left edge
  - `J2` USB-C receptacle: `(85.0, 15.0)` on right edge (`5.1 kΩ` CC1/CC2 pull-downs)
  - `J3` 2-pin Molex Micro-Fit 3.0 (`+12V_IN` / `GND`): `(85.0, 38.0)` on right edge
  - `D1..D8` `SK6812-MINI` RGB bar: `Y = 48.0`, `X = 16.00..69.00` (`7.57 mm` pitch)
  - `BZ1` 12 mm piezo (`PS1240P02BT`): `(20.0, 20.0)`
  - `DISP1` 0.96" I2C OLED (`24 x 14 mm` active window): centered at `(52.0, 26.0)`, 4-pin header at `Y = 38.5`
  - `SW1` mute/sensitivity tactile button: `(76.0, 27.5)`
- **Bottom (`L4`) zone:** `STM32G431CBT6`, `24 MHz` HSE, `LMR36520` buck, LDOs, and SWD/UART pads (`X > 40 mm`, max component height `3.2 mm`).

## STM32G431CBT6 Pinout

Always take physical LQFP-48 pin numbers from ST datasheet `DS12589` / KiCad's stock `STM32G431CBTx` symbol. `24.000 MHz` HSE (`±10 ppm`) sits on `PF0/PF1` for `170 MHz` SYSCLK and `48 MHz` USB FS.

| Pin | Signal | Peripheral | Notes |
| :---: | :--- | :--- | :--- |
| `PA0` | `RF_ENV_LOG` | `ADC1_IN1` | Buffered `AD8318 VOUT`, `20.000 kHz` via `TIM2_TRGO -> DMA1_Ch1` |
| `PA1` | `RF_ENV_TEMP` | `ADC2_IN2` | `AD8318 TEMP` (`~2 mV/C`) |
| `PA2` | `VIN_12V_SENSE` | `ADC1_IN3` | `100k/10k` divider + `3.3V` clamp (`0-33 V` -> `0-3.0 V`) |
| `PA3` | `VREF_DIAG` | `ADC2_IN3` | Optional mid-rail diagnostic |
| `PA4..PA7` | `CC1120_CS_N/SCK/MISO/MOSI` | `SPI1` | Optional RX-only RSSI channel scanner |
| `PB0 / PB1` | `CC1120_GPIO0 / RESET_N` | `EXTI0 / GPIO` | Carrier-sense strobe & reset |
| `PB2` | `RF_LNA_EN` | `GPIO` | Active-high `LNA1+LNA2` bias switch (`10k` pull-down) |
| `PB10` | `RF_DET_EN` | `GPIO` | `AD8318 ENBL` (`10k` pull-down) |
| `PB11` | `STAT_LED_GRN` | `GPIO` | Green heartbeat LED |
| `PA8` | `LED_BAR_DIN` | `TIM1_CH1 + DMA1_Ch2` | `800 kHz` NZR via `74AHCT1G125` level shifter |
| `PB14` | `BUZZER_PWM` | `TIM15_CH1` | `2.7 kHz` PWM to low-side MOSFET |
| `PB6 / PB7` | `OLED_SCL / SDA` | `I2C1` (400 kHz) | Set `PWR_CR3_UCPD1_DBDIS` at boot to release `PB6` pull-down |
| `PB5` | `OLED_RES_N` | `GPIO` | Optional reset (NC on 4-pin OLED modules) |
| `PC13` | `BTN_MUTE_SENS` | `EXTI13` | Active-low (`< 1.0 s` mute, `>= 1.5 s` cycle mode) |
| `PA9 / PA10` | `DBG_UART_TX / RX` | `USART1` | Debug header |
| `PA11 / PA12` | `USB_DM / DP` | `USB` | USB-C FS via `22 Ω` + `USBLC6-2SC6` |
| `PA13 / PA14` | `SWDIO / SWCLK` | `SWD` | 4-pin debug header (`DNP`) |
| `PB8` | `BOOT0` | `BOOT0` | `10k` pull-down + DFU test pad |

## Power Rails

- `+12V_IN` (`J3`, `9-16 V` nominal, `40 V` load-dump clamped) -> `LMR36520` `400 kHz` buck -> `+5.10V_BUCK`
- `+5V_USB` (`J2`) and `+5.10V_BUCK` OR-ed via `LM66200` into `+5.0V_SYS` (`600 mA` max)
- `+5.0V_RF`: Pi-filtered (`FB1`) from `+5.0V_SYS` for `AD8318` (`4.5-5.5 V`, `68 mA` typ)
- `+3.3V_DIG` (`TPS73633`): MCU `VDD`, OLED, switch, heartbeat LED
- `+3.3V_ANA` (`TPS7A2033`): `LNA1`, `LNA2`, `CC1120`, MCU `VDDA`
- `+3.0V_VREF` (`REF3030`, `3.000 V ±0.2%`): MCU `VREF+` and `OPA376` buffer rail
