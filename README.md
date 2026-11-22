# UK 380-385 MHz RF Proximity Alert

A work-in-progress passive RF detector for vehicles that flags nearby UK emergency-service radios on the Airwave TETRA uplink band (similar idea to a Target Blu Eye). It looks strictly at RF envelope power and TDMA burst timing, with no I/Q demodulation, no TETRA frame parsing or decryption, and no transmit hardware.

> **Status:** The Python RF/DSP simulation, C11 DSP and alert state machine, link-budget script, and 3D-printable enclosure STLs all build and pass tests. Schematic is drafted, PCB is currently just a mechanical floorplan + RF spine (still needs full netlist import and routing in KiCad), and the STM32G4 peripheral stubs in `firmware/main.c` still need Cube HAL hookup on real hardware. Docs site: https://bomberrie.github.io/rf-alert-device/

<p align="center">
  <img src="docs/images/cad_enclosure_iso.png" alt="Assembled enclosure front view" width="48%" />
  <img src="docs/images/cad_enclosure_rear.png" alt="Assembled enclosure rear I/O view" width="48%" />
</p>

## How it works

UK Airwave TETRA splits its UHF allocation across a 10 MHz duplex offset: fixed base stations broadcast continuously on 390-395 MHz, while vehicle radios and handhelds (plus DMO) transmit on 380-385 MHz. If you don't kill 390-395 MHz ahead of the first amplifier, local masts swamp the detector and trigger nonstop false alerts.

Inside 380-385 MHz, TETRA mobiles transmit 4-slot TDMA bursts (14.167 ms per slot in a 56.67 ms frame, repeating at 17.647 Hz). The STM32 samples the filtered AD8318 log-detector voltage at 20.000 kHz, runs a 3.2 ms morphological opening filter to strip short ignition spikes, tracks an adaptive noise floor, and checks Goertzel power at 17.647 Hz (and its 35.294 Hz / 70.588 Hz harmonics) alongside burst slot widths before driving an 8-LED bar and piezo buzzer.

<p align="center">
  <img src="docs/images/tdma_envelope_sim.png" alt="Simulated AD8318 TDMA envelope and deglitching" width="92%" />
</p>

**ESN caveat:** UK emergency services are migrating from Airwave TETRA onto the 4G/5G LTE Emergency Services Network (ESN) on commercial Band 20 (800 MHz), Band 3 (1800 MHz), and Band 1 (2100 MHz), with dual-running currently slated through late 2029. Passive RF envelope detection works on Airwave because 380-385 MHz is dedicated to public-safety uplinks. It cannot tell a police car on commercial LTE apart from someone's phone in the next lane without inspecting traffic, which this project does not do.

## Hardware notes

<p align="center">
  <img src="docs/images/pcb_3d_iso.png" alt="KiCad 3D PCB floorplan" width="49%" />
  <img src="docs/images/pcb_3d_rf_detail.png" alt="KiCad 3D RF front-end close-up" width="49%" />
</p>

<p align="center">
  <img src="docs/images/pcb_3d_bottom.png" alt="KiCad 3D bottom L4 view" width="49%" />
  <img src="docs/images/pcb_layout.png" alt="KiCad 2D PCB floorplan" width="49%" />
</p>

<p align="center">
  <img src="docs/images/system_block_diagram.png" alt="System RF, power, and DSP block diagram" width="96%" />
</p>

RF signal chain:

```text
SMA -> ESD -> SAW1 -> LNA1 -> SAW2 -> LNA2 -> LPF -> AD8318 -> OPA376 -> STM32 ADC
```

Putting the first 382.5 MHz SAW filter (AM382S838) directly behind the ESD112 diode keeps nearby 390-395 MHz towers and 800/1800/2100 MHz cellular signals out of LNA1 (PSA4-5043+). Cascading two SAWs gives 56.3 dB rejection at 390-395 MHz in the link budget (+30.90 dB total gain, 3.70 dB Friis noise figure, -95.0 dBm MDS at the SMA port). A -10 dB resistive tap after SAW2 can optionally feed a CC1120 for 25 kHz narrowband RSSI scanning, with its TX PA terminated in 49.9 Ω.

Went with an STM32G431CBT6 instead of an ESP32 so there isn't a 2.4 GHz radio screaming next to the LNA, and clocked it from a 24 MHz crystal (`PF0`/`PF1`). Note that the AD8318 needs 4.5-5.5 V (~68 mA), not 3.3 V, so it runs off a Pi-filtered +5.0V_RF feed while the LNAs and `VDDA` stay on a low-noise TPS7A2033 3.3 V LDO. Also watch the AD8318 polarity: its output voltage drops as RF power rises (-24.5 mV/dB, 2.100 V at -65 dBm detector input), buffered through a 4.5 kHz Sallen-Key OPA376 filter referenced to 3.000 V (REF3030) into `PA0`.

For 12V/24V vehicle power, J3 (Molex Micro-Fit) goes through a 1.5 A PPTC, a 3000 W SMDJ26A load-dump TVS, an IPD50P04P4L-11 reverse-polarity P-FET, and a 65 V-rated LMR36520 buck set to 400 kHz (+5.10 V), OR-ed with USB-C (5.1 kΩ CC pull-downs) through an LM66200 so bench USB doesn't back-feed the car loom. Peak draw works out to ~246 mA at 13.8 V. Full board coordinates, STM32 pinout, and parts list are in [hardware/README.md](hardware/README.md), [hardware/HARDWARE_DESIGN.md](hardware/HARDWARE_DESIGN.md), and [hardware/BOM.csv](hardware/BOM.csv).

## Enclosure

<p align="center">
  <img src="docs/images/cad_exploded.png" alt="Exploded enclosure and PCB assembly" width="49%" />
  <img src="docs/images/cad_mount_detail.png" alt="Underside dovetail and visor/dash mount detail" width="49%" />
</p>

<p align="center">
  <img src="docs/images/cad_dimensions_drawing.png" alt="Mechanical envelope and coordinate blueprint" width="96%" />
</p>

The case in `cad/enclosure.scad` is a 91 x 61 x 23.5 mm two-piece shell using M2.5 x 4 mm heat-set inserts, internal light baffles between the 8 LEDs, an OLED bezel, and a 45° bottom dovetail rail that slides onto a 15° dash or sun-visor mount (`cad/stl/visor_dash_mount.stl`).

Print it in **ASA**, **ABS**, or **annealed PETG-HT**, and keep carbon-fiber filament away from the left SMA edge. Standard PLA melts on a UK dashboard in summer. Use the dash or visor mount rather than sticking it inside the swept windscreen area (UK MOT Zone A rules only allow 10 mm obstructions in front of the driver).

To re-export STLs using `openscad`:

```bash
openscad -D 'render_part="bottom"' -o cad/stl/bottom_shell.stl cad/enclosure.scad
openscad -D 'render_part="top"'    -o cad/stl/top_shell.stl cad/enclosure.scad
openscad -D 'render_part="mount"'  -o cad/stl/visor_dash_mount.stl cad/enclosure.scad
openscad -D 'render_part="button"' -o cad/stl/button_cap.stl cad/enclosure.scad
```

## Building & testing

Requires `python3` (stdlib only) and `gcc`:

```bash
python3 hardware/RF_LINK_BUDGET.py
python3 -m unittest discover -s sim -v
make -C firmware clean test
```

## TODO / Before fab

See [TODO.md](TODO.md) for the full scratchpad. The main blockers before ordering boards are:

- Finish wiring `hardware/kicad/rf_alert_device.kicad_sch` (U6 LQFP-48 pin numbers now match ST datasheet DS12589, still needs wire connections), import the netlist into `hardware/kicad/floorplan_wip/rf_alert_device.kicad_pcb`, place passives, fix the BZ1 courtyard / F.Cu zone overlap, route L1/L3/L4, and pass ERC/DRC.
- Verify AM382S838 SAW stock and 6-pin padout, and finish the STM32CubeG4 HAL bodies in `firmware/main.c`.

## Legal note

For passive RF presence/envelope experimentation only. Listening to or decoding non-public radio transmissions is an offence under section 48 of the UK Wireless Telegraphy Act 2006; do not modify this design to demodulate or log emergency-services traffic, and ensure any vehicle installation complies with UK Construction and Use windscreen rules and UN ECE R10 / UKCA EMC requirements.
