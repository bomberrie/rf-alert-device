# Mechanical CAD & 3D Printing Notes

CAD source: [`enclosure.scad`](./enclosure.scad)  
Exported meshes: [`stl/`](./stl/)

## Exporting STLs with OpenSCAD

All meshes in `cad/stl/` can be regenerated from `enclosure.scad` via OpenSCAD CLI:

```bash
openscad -D 'render_part="bottom"' -o stl/bottom_shell.stl enclosure.scad
openscad -D 'render_part="top"'    -o stl/top_shell.stl enclosure.scad
openscad -D 'render_part="mount"'  -o stl/visor_dash_mount.stl enclosure.scad
openscad -D 'render_part="button"' -o stl/button_cap.stl enclosure.scad
openscad -D 'render_part="pcb"'    -o stl/pcb_assembly_mockup.stl enclosure.scad
```

## Enclosure Dimensions & Fitment

Coordinates match the PCB datum (`(0, 0, 0)` at bottom-left top copper `L1`):

- **Outer size:** `91.0 x 61.0 x 23.5 mm` (`4.5 mm` corner radius, `2.40 mm` wall, `Z = -11.0..+12.5 mm`).
- **PCB cavity:** `86.2 x 56.2 mm` (`0.60 mm` clearance per side around the `85 x 55 x 1.6 mm` board), `1.40 mm` air gap below `L4` components, `1.0 mm` ceiling clearance above the `9.5 mm` piezo.
- **Parting seam:** `Z = +0.5 mm` tongue-and-groove lip (`1.2 mm` tall, `0.20 mm` clearance).
- **Cutouts:**
  - `J1` SMA (`0, 27.5`): `Ø 7.6 mm` split bore centered at `Z = -0.8 mm`, leaving `6.5 mm` of barrel exposed.
  - `J2` USB-C (`85, 15.0`): `9.8 x 4.2 mm` cutout + boot pocket.
  - `J3` Molex Micro-Fit 3.0 (`85, 38.0`): `10.2 x 6.8 mm` cutout.
  - `DISP1` OLED (`52, 26.0`): `24.0 x 14.0 mm` bezel window + internal light shroud clear of the `Y = 38.5` header.
  - `D1..D8` LED bar (`Y = 48.0`): `58.0 x 5.2 mm` slot with `0.8 mm` diffuser recess and 7 internal crosstalk ribs.
  - `BZ1` piezo (`20, 20.0`): 4 parallel `1.5 mm` acoustic slots inside a `Ø 12.0 mm` circle + `Ø 13.4/16.0 mm` concentrator ring.
  - `SW1` button (`76, 27.5`): `Ø 6.8 mm` bore + guide collar for `button_cap.stl`.
- **Dovetail mount:** `45°` self-supporting bottom channel (`20 mm` opening to `26 mm` top, `3.0 mm` deep, closed stop at `Y = 50.0 mm`) mating with the `15°` tilted `visor_dash_mount.stl`.

## Hardware & Fasteners

- **Heat-set inserts (4x):** `M2.5 x 4.0 mm` brass knurled (OD `3.5-3.8 mm`), pressed into `Ø 3.40 x 6.0 mm` top-shell boss bores at `(4,4)`, `(81,4)`, `(4,51)`, `(81,51)`. Keep flush or `0.2 mm` recessed so inserts do not short outside the `5.50 mm` PCB GND pads.
- **Screws (4x):** `M2.5 x 12 mm` socket head cap screws (DIN 912), inserted from the bottom counterbores (`Ø 5.50 mm`).
- **Dash adhesive:** `3M VHB 5952` (`50 x 44 mm`, rated to `93 °C` continuous).

## Material & Print Orientation

**Do not print in PLA.** A parked UK car dashboard reaches `75-85 °C` in summer; PLA (`Tg ~ 55-60 °C`) will warp and fail.

- **Recommended filaments:** **ASA** (`95-100 °C` HDT, UV-stable, matte finish), **ABS**, or **annealed PETG-HT / PC-ABS** (`85-110 °C` HDT). Keep carbon-fiber-filled filaments away from the `J1` SMA edge because carbon fiber is conductive/lossy at `382.5 MHz`.
- **Printing (no supports needed):**
  - `bottom_shell.stl`: bottom face down (`Z = -11.0` on bed), `0.20 mm` layers, 4 perimeters, 25% gyroid.
  - `top_shell.stl`: top bezel down (`Z = +12.5` on bed), `0.16-0.20 mm` layers, 4 perimeters.
  - `visor_dash_mount.stl`: **rotate 90° onto its side (`X = ±25`)** so layer lines run along the visor spring-clip flex axis instead of across it; 100% infill / 5 perimeters.
  - `button_cap.stl`: flange down, `0.12-0.16 mm` layers, 100% infill.
