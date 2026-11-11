// Two-piece automotive enclosure for the 85x55 mm 380-385 MHz RF alert board.
//
// Origin (0, 0, 0) = bottom-left corner of PCB on top copper (L1).
//   +X: 0..85 mm, +Y: 0..55 mm, +Z: up out of top face (L4 is at Z = -1.6 mm).
//
// CLI export examples:
//   openscad -D 'render_part="bottom"' -o stl/bottom_shell.stl enclosure.scad
//   openscad -D 'render_part="top"'    -o stl/top_shell.stl enclosure.scad
//   openscad -D 'render_part="mount"'  -o stl/visor_dash_mount.stl enclosure.scad
//   openscad -D 'render_part="button"' -o stl/button_cap.stl enclosure.scad
//   openscad -D 'render_part="pcb"'    -o stl/pcb_assembly_mockup.stl enclosure.scad

render_part = "assembly"; // "assembly", "exploded", "bottom", "top", "mount", "button", "pcb"
$fn = 48;

// PCB dimensions and mounting holes
pcb_x = 85.0;
pcb_y = 55.0;
pcb_t = 1.6;
pcb_r = 2.0;

mount_holes = [
    [4.0,  4.0],
    [81.0, 4.0],
    [4.0,  51.0],
    [81.0, 51.0]
];
mh_drill_d = 2.70;
mh_pad_d   = 5.50;

// Edge & HMI positions
sma_y       = 27.5;
usbc_y      = 15.0;
molex_y     = 38.0;

oled_cx     = 52.0;
oled_cy     = 26.0;
oled_win_w  = 24.0;
oled_win_h  = 14.0;

led_y       = 48.0;
led_x_list  = [16.00, 23.57, 31.14, 38.71, 46.29, 53.86, 61.43, 69.00];

buzzer_cx   = 20.0;
buzzer_cy   = 20.0;
buzzer_d    = 12.0;
buzzer_h    = 9.5;

btn_cx      = 76.0;
btn_cy      = 27.5;

/* [Enclosure Parametric Dimensions & Tolerances] */
pcb_clr         = 0.60;   // Radial clearance around PCB (per side)
wall_t          = 2.40;   // Enclosure outer wall thickness
corner_r_in     = 2.10;   // Inner cavity corner radius
corner_r_out    = corner_r_in + wall_t; // 4.50 mm outer corner radius

// Inner & outer enclosure XY bounds
in_x0 = -pcb_clr;
in_x1 = pcb_x + pcb_clr;
in_y0 = -pcb_clr;
in_y1 = pcb_y + pcb_clr;
in_w  = in_x1 - in_x0;    // 86.2 mm
in_d  = in_y1 - in_y0;    // 56.2 mm

out_x0 = in_x0 - wall_t;  // -3.0 mm
out_x1 = in_x1 + wall_t;  // 88.0 mm
out_y0 = in_y0 - wall_t;  // -3.0 mm
out_y1 = in_y1 + wall_t;  // 58.0 mm
out_w  = out_x1 - out_x0; // 91.0 mm
out_d  = out_y1 - out_y0; // 61.0 mm

// Z Stackup (relative to PCB Top L1 = 0.0)
l4_max_h        = 3.20;   // Max bottom component height (Z = -1.6 .. -4.8)
bot_comp_clr    = 1.40;   // Air gap below L4 components
z_in_floor      = -(pcb_t + l4_max_h + bot_comp_clr); // -6.2 mm
z_dovetail_roof = -8.00;  // 1.8 mm solid roof above dovetail channel
z_out_bot       = -11.00; // Outer bottom surface (3.0 mm deep dovetail)

z_split         = 0.50;   // Main shell parting plane
lip_h           = 1.20;   // Alignment tongue height on bottom shell
lip_clr         = 0.20;   // Fitment clearance for tongue-and-groove seam

z_in_ceil       = 10.50;  // 1.0 mm clearance above 9.5 mm buzzer
top_wall_t      = 2.00;
z_out_top       = z_in_ceil + top_wall_t; // 12.50 mm

// M2.5 Fasteners & Heat-Set Inserts
m25_clr_d       = 2.80;
m25_cb_d        = 5.50;
m25_cb_z        = -7.60;  // Floor of screw head counterbore (for M2.5x12 SHCS)
standoff_od     = 6.00;
top_boss_od     = 6.60;
top_boss_tip_od = 5.40;   // Fits within 5.50 mm PCB GND pad keepout
insert_bore_d   = 3.40;   // M2.5 x 4.0 mm brass heat-set insert bore
insert_bore_h   = 6.00;

// Dovetail Mount Parameters (Bottom Female Channel along Y, centered at X=42.5)
dt_cx           = 42.50;
dt_open_w       = 20.00;  // Width at Z = -11.0
dt_top_w        = 26.00;  // Width at Z = -8.0 (45-deg self-supporting angle)
dt_depth        = 3.00;
dt_y_stop       = 50.00;  // Stops 8 mm short of rear edge
dt_clr          = 0.30;   // Radial clearance for sliding mount

// Helper primitives

module rounded_rect_2d(x0, y0, w, d, r) {
    hull() {
        for (ix = [x0 + r, x0 + w - r])
            for (iy = [y0 + r, y0 + d - r])
                translate([ix, iy]) circle(r = r);
    }
}

module rounded_box(x0, y0, z0, w, d, h, r) {
    translate([0, 0, z0])
        linear_extrude(height = h)
            rounded_rect_2d(x0, y0, w, d, r);
}

// Bottom shell

module bottom_shell() {
    difference() {
        union() {
            // Main outer tub from z_out_bot (-11.0) to z_split (+0.5)
            rounded_box(out_x0, out_y0, z_out_bot, out_w, out_d, z_split - z_out_bot, corner_r_out);

            // Inner perimeter alignment lip (+0.5 .. +1.7), cleared at connector zones
            difference() {
                rounded_box(in_x0 - wall_t*0.45, in_y0 - wall_t*0.45, z_split,
                            in_w + wall_t*0.90, in_d + wall_t*0.90, lip_h, corner_r_in + wall_t*0.45);
                rounded_box(in_x0 - 0.05, in_y0 - 0.05, z_split - 0.1,
                            in_w + 0.10, in_d + 0.10, lip_h + 0.2, corner_r_in);
                // Clear lip at SMA (left) and USB-C / Molex (right)
                translate([-5, sma_y - 5.5, z_split - 0.1]) cube([8, 11, lip_h + 0.2]);
                translate([pcb_x - 2, usbc_y - 6.0, z_split - 0.1]) cube([8, 12, lip_h + 0.2]);
                translate([pcb_x - 2, molex_y - 6.0, z_split - 0.1]) cube([8, 12, lip_h + 0.2]);
            }
        }

        // Inner cavity above z_in_floor (-6.2)
        rounded_box(in_x0, in_y0, z_in_floor, in_w, in_d, z_split - z_in_floor + 2.0, corner_r_in);

        // Left Edge: SMA U-slot (centered at Y=27.5, Z=-0.8, D=7.6 mm)
        translate([out_x0 - 1.0, sma_y, -0.8])
            rotate([0, 90, 0])
                cylinder(d = 7.6, h = wall_t + 2.0);
        translate([out_x0 - 1.0, sma_y - 3.8, -0.8])
            cube([wall_t + 2.0, 7.6, z_split - (-0.8) + 2.0]);

        // Right Edge: Solder/overhang relief at USB-C & Molex
        translate([in_x1 - 0.5, usbc_y - 4.9, -0.4]) cube([wall_t + 1.5, 9.8, 2.5]);
        translate([in_x1 - 0.5, molex_y - 5.1, -0.4]) cube([wall_t + 1.5, 10.2, 2.5]);

        // Rear lower intake ventilation slots (Y = 55.6..58.0, Z = -5.2..-1.4)
        for (vx = [18, 25, 32, 52, 59, 66]) {
            translate([vx - 1.25, in_y1 - 0.5, -5.2])
                cube([2.5, wall_t + 1.0, 3.8]);
        }

        // Bottom Female Dovetail Rail (45-deg self-supporting channel along Y)
        hull() {
            translate([dt_cx - dt_open_w/2, out_y0 - 0.5, z_out_bot - 0.05])
                cube([dt_open_w, dt_y_stop - out_y0 + 0.5, 0.05]);
            translate([dt_cx - dt_top_w/2, out_y0 - 0.5, z_dovetail_roof - 0.05])
                cube([dt_top_w, dt_y_stop - out_y0 + 0.5, 0.05]);
        }
        // Lead-in chamfer at front entry
        translate([dt_cx - dt_top_w/2 - 0.5, out_y0 - 0.1, z_out_bot - 0.1])
            cube([dt_top_w + 1.0, 1.5, dt_depth + 0.2]);
    }

    // Add 4x PCB Standoffs with counterbored M2.5 through-holes
    difference() {
        for (p = mount_holes) {
            translate([p[0], p[1], z_in_floor - 0.1])
                cylinder(d = standoff_od, h = (-pcb_t) - z_in_floor + 0.1);
        }
        for (p = mount_holes) {
            translate([p[0], p[1], z_out_bot - 0.2])
                cylinder(d = m25_clr_d, h = (-pcb_t) - z_out_bot + 0.5);
            translate([p[0], p[1], z_out_bot - 0.2])
                cylinder(d = m25_cb_d, h = m25_cb_z - z_out_bot + 0.2);
        }
    }

    // Re-punch through-holes & counterbores in bottom floor
    // (Handled cleanly by cutting directly from bottom_shell in final assembly)
}

module bottom_shell_clean() {
    difference() {
        union() {
            bottom_shell();
            for (p = mount_holes) {
                translate([p[0], p[1], z_in_floor - 0.1])
                    cylinder(d = standoff_od, h = (-pcb_t) - z_in_floor + 0.1);
            }
        }
        for (p = mount_holes) {
            translate([p[0], p[1], z_out_bot - 0.2])
                cylinder(d = m25_clr_d, h = (-pcb_t) - z_out_bot + 0.5);
            translate([p[0], p[1], z_out_bot - 0.2])
                cylinder(d = m25_cb_d, h = m25_cb_z - z_out_bot + 0.2);
        }
    }
}

// Top shell

module top_shell() {
    difference() {
        union() {
            // Main upper shell from z_split (+0.5) to z_out_top (+12.5)
            rounded_box(out_x0, out_y0, z_split, out_w, out_d, z_out_top - z_split, corner_r_out);
        }

        // Hollow interior cavity up to z_in_ceil (+10.5)
        rounded_box(in_x0, in_y0, z_split - 0.2, in_w, in_d, z_in_ceil - z_split + 0.2, corner_r_in);

        // Perimeter tongue-and-groove mating recess (+0.5 .. +1.9)
        difference() {
            rounded_box(in_x0 - wall_t*0.45 - lip_clr, in_y0 - wall_t*0.45 - lip_clr, z_split - 0.1,
                        in_w + wall_t*0.90 + 2*lip_clr, in_d + wall_t*0.90 + 2*lip_clr,
                        lip_h + lip_clr + 0.1, corner_r_in + wall_t*0.45 + lip_clr);
        }

        // Left Edge: SMA upper arch clearance (centered at Y=27.5, Z=-0.8, D=7.6)
        translate([out_x0 - 1.0, sma_y, -0.8])
            rotate([0, 90, 0])
                cylinder(d = 7.6, h = wall_t + 2.0);

        // Right Edge: USB-C cutout (Y=15.0, Z=0..3.3 + clearance -> +0.5..+4.2) + boot pocket
        translate([in_x1 - 0.5, usbc_y - 4.9, z_split - 0.2])
            cube([wall_t + 1.5, 9.8, 3.9]);
        translate([out_x0 + out_w - 1.2, usbc_y - 6.2, z_split - 0.2])
            cube([2.0, 12.4, 5.5]);

        // Right Edge: Molex Micro-Fit 3.0 2-pin cutout (Y=38.0, Z=0..5.5 -> +0.5..+6.4)
        translate([in_x1 - 0.5, molex_y - 5.1, z_split - 0.2])
            cube([wall_t + 1.5, 10.2, 6.1]);
        translate([out_x0 + out_w - 0.9, molex_y - 5.8, z_split - 0.2])
            cube([1.5, 11.6, 6.8]);

        // Top Lid: 0.96" OLED viewing window (24.0 x 14.0 mm centered at (52.0, 26.0))
        translate([oled_cx - oled_win_w/2, oled_cy - oled_win_h/2, z_in_ceil - 0.2])
            cube([oled_win_w, oled_win_h, top_wall_t + 0.5]);
        // Chamfered viewing bezel recess on top
        hull() {
            translate([oled_cx - oled_win_w/2, oled_cy - oled_win_h/2, z_in_ceil + 0.3])
                cube([oled_win_w, oled_win_h, 0.1]);
            translate([oled_cx - oled_win_w/2 - 1.8, oled_cy - oled_win_h/2 - 1.8, z_out_top - 0.05])
                cube([oled_win_w + 3.6, oled_win_h + 3.6, 0.15]);
        }

        // Top Lid: 8x RGB LED light-bar slot (Y=48.0, X=16.0..69.0) + diffuser recess
        translate([13.5, led_y - 2.6, z_in_ceil - 0.2])
            cube([58.0, 5.2, top_wall_t + 0.5]);
        translate([13.0, led_y - 3.1, z_out_top - 1.0])
            cube([59.0, 6.2, 1.2]);

        // Top Lid: Piezo buzzer acoustic grille centered at (20.0, 20.0)
        // 4 parallel acoustic slots clipped within Ø 12.0 mm circle
        intersection() {
            translate([buzzer_cx, buzzer_cy, z_in_ceil - 0.2])
                cylinder(d = buzzer_d, h = top_wall_t + 0.5);
            union() {
                for (dy = [-4.2, -1.4, 1.4, 4.2]) {
                    translate([buzzer_cx - 6.5, buzzer_cy + dy - 0.75, z_in_ceil - 0.2])
                        cube([13.0, 1.5, top_wall_t + 0.5]);
                }
            }
        }
        // Subtle 0.4 mm circular grille dish on top face
        translate([buzzer_cx, buzzer_cy, z_out_top - 0.4])
            cylinder(d = buzzer_d + 1.5, h = 0.6);

        // Top Lid: Tactile button bore & finger dish at (76.0, 27.5)
        translate([btn_cx, btn_cy, z_in_ceil - 0.2])
            cylinder(d = 6.8, h = top_wall_t + 0.5);
        translate([btn_cx, btn_cy, z_out_top - 0.8])
            cylinder(d = 10.4, h = 1.0);

        // Side Ventilation Slots (Z = +3.5 .. +8.5)
        // Left wall (clear of SMA at Y=27.5)
        for (vy = [7.0, 11.0, 15.0, 19.0]) {
            translate([out_x0 - 0.5, vy - 1.0, 3.5]) cube([wall_t + 1.0, 2.0, 5.0]);
        }
        // Right wall (between J2/J3 and above J3)
        for (vy = [24.0, 28.0, 47.0, 51.0]) {
            translate([in_x1 - 0.5, vy - 1.0, 3.5]) cube([wall_t + 1.0, 2.0, 5.0]);
        }
        // Rear wall exhaust vents (aligned with bottom intake vents)
        for (vx = [18, 25, 32, 52, 59, 66]) {
            translate([vx - 1.25, in_y1 - 0.5, 3.5]) cube([2.5, wall_t + 1.0, 5.0]);
        }
    }

    // Internal Features descending from ceiling (Z = z_in_ceil = +10.5)
    // 1) 4x M2.5 Heat-Set Insert Bosses
    difference() {
        for (p = mount_holes) {
            translate([p[0], p[1], 1.5])
                cylinder(d = top_boss_od, h = z_in_ceil - 1.5 + 0.1);
            translate([p[0], p[1], 0.0])
                cylinder(d = top_boss_tip_od, h = 1.6);
        }
        for (p = mount_holes) {
            translate([p[0], p[1], -0.1])
                cylinder(d = insert_bore_d, h = insert_bore_h + 0.1);
        }
    }

    // 2) OLED light-blocking shroud descending to Z = +6.5 (clear of Y=38.5 header)
    difference() {
        translate([oled_cx - oled_win_w/2 - 1.2, oled_cy - oled_win_h/2 - 1.2, 6.5])
            cube([oled_win_w + 2.4, oled_win_h + 2.4, z_in_ceil - 6.5 + 0.1]);
        translate([oled_cx - oled_win_w/2, oled_cy - oled_win_h/2, 6.3])
            cube([oled_win_w, oled_win_h, z_in_ceil - 6.3 + 0.3]);
    }

    // 3) 8x LED Light-Pipe Skirt & Optical Crosstalk Baffles (Z = +3.5 .. +11.3)
    difference() {
        translate([12.5, led_y - 3.6, 3.5])
            cube([60.0, 7.2, z_in_ceil - 3.5 + 0.1]);
        translate([13.5, led_y - 2.6, 3.3])
            cube([58.0, 5.2, z_in_ceil - 3.3 + 0.3]);
    }
    // 7 midpoint baffles separating D1..D8 (pitch 7.57 mm)
    for (i = [0 : 6]) {
        mid_x = (led_x_list[i] + led_x_list[i+1]) / 2;
        translate([mid_x - 0.5, led_y - 2.7, 3.5])
            cube([1.0, 5.4, z_in_ceil - 3.5 + 0.8]);
    }

    // 4) Piezo Buzzer Acoustic Concentrator Ring (Z = +9.8 .. +10.5)
    difference() {
        translate([buzzer_cx, buzzer_cy, 9.8])
            cylinder(d = 16.0, h = z_in_ceil - 9.8 + 0.1);
        translate([buzzer_cx, buzzer_cy, 9.6])
            cylinder(d = 13.4, h = z_in_ceil - 9.6 + 0.3);
    }

    // 5) Tactile Button Plunger Guide Collar (Z = +6.6 .. +10.5)
    difference() {
        translate([btn_cx, btn_cy, 6.6])
            cylinder(d = 9.6, h = z_in_ceil - 6.6 + 0.1);
        translate([btn_cx, btn_cy, 6.4])
            cylinder(d = 6.8, h = z_in_ceil - 6.4 + 0.3);
    }
}

// Tactile button cap plunger

module button_cap() {
    translate([btn_cx, btn_cy, 0]) {
        // Retention flange (Z = 6.0 .. 7.2)
        translate([0, 0, 6.0]) cylinder(d = 8.6, h = 1.2);
        // Guide shaft (Z = 7.2 .. 13.0)
        translate([0, 0, 7.2]) cylinder(d = 6.4, h = 5.8);
    }
}

// Automotive visor / dash mount

module visor_dash_mount() {
    // Print-friendly dual-purpose mount:
    //   - Flat VHB base (50 x 44 mm) for dashboard or windshield ball-adapter
    //   - Integrated spring sun-visor clip arm along rear
    //   - 15-deg driver-tilted male dovetail sled matching bottom_shell channel
    base_w = 50.0;
    base_d = 44.0;
    base_t = 3.2;

    male_open_w = dt_open_w - 2*dt_clr; // 19.4 mm
    male_top_w  = dt_top_w  - 2*dt_clr; // 25.4 mm
    male_h      = dt_depth  - dt_clr;   // 2.7 mm
    sled_len    = 40.0;

    // Flat Dash / VHB Base
    translate([dt_cx - base_w/2, 4.0, -24.0])
        rounded_box(0, 0, 0, base_w, base_d, base_t, 3.0);

    // 15-deg Tilted Riser & Male Dovetail Sled
    translate([dt_cx, 26.0, -16.5])
        rotate([15, 0, 0]) {
            // Riser neck
            translate([-male_open_w/2, -sled_len/2, -5.5])
                cube([male_open_w, sled_len, 5.6]);
            // Male dovetail tongue
            hull() {
                translate([-male_open_w/2, -sled_len/2, 0])
                    cube([male_open_w, sled_len, 0.05]);
                translate([-male_top_w/2, -sled_len/2, male_h - 0.05])
                    cube([male_top_w, sled_len, 0.05]);
            }
            // Rear travel stop tab
            translate([-14.0, sled_len/2 - 2.0, -2.0])
                cube([28.0, 3.0, male_h + 2.5]);
        }

    // Integrated Twin Sun-Visor Spring Clips (flanking center riser at X = -24..-13 and +13..+24)
    for sx = [-24.0, 13.0] {
        translate([dt_cx + sx, 44.5, -24.0])
            cube([11.0, 4.5, 8.4]);
        translate([dt_cx + sx, 11.5, -24.0 + 5.6])
            cube([11.0, 37.5, 2.8]);
    }
}

// PCB assembly reference mockup

module pcb_assembly_mockup() {
    // 1) 85 x 55 x 1.6 mm FR4 board with 4x M2.5 holes
    color([0.1, 0.45, 0.2])
    difference() {
        rounded_box(0, 0, -pcb_t, pcb_x, pcb_y, pcb_t, pcb_r);
        for (p = mount_holes)
            translate([p[0], p[1], -pcb_t - 0.1])
                cylinder(d = mh_drill_d, h = pcb_t + 0.2);
    }

    // 2) J1 SMA Edge-Launch (0, 27.5)
    color([0.85, 0.7, 0.25]) {
        translate([-1.6, sma_y - 3.2, -4.0]) cube([1.6, 6.4, 6.4]);
        translate([-9.5, sma_y, -0.8]) rotate([0, 90, 0]) cylinder(d = 6.35, h = 8.0);
    }

    // 3) J2 USB-C (85, 15.0)
    color([0.75, 0.75, 0.78])
        translate([78.0, usbc_y - 4.5, 0]) cube([7.5, 9.0, 3.3]);

    // 4) J3 Molex Micro-Fit 3.0 (85, 38.0)
    color([0.18, 0.18, 0.2])
        translate([75.0, molex_y - 4.5, 0]) cube([11.0, 9.0, 5.5]);

    // 5) RF Shield Can (X=3..35, Y=28..43, H=3.5)
    color([0.78, 0.8, 0.82])
        translate([3.0, 28.0, 0]) cube([32.0, 15.0, 3.5]);

    // 6) D1..D8 SK6812-MINI RGB LEDs
    color([0.95, 0.95, 0.95])
        for (lx = led_x_list)
            translate([lx - 1.6, led_y - 1.4, 0]) cube([3.2, 2.8, 1.5]);

    // 7) BZ1 Piezo Buzzer (20, 20)
    color([0.15, 0.15, 0.18])
        translate([buzzer_cx, buzzer_cy, 0]) cylinder(d = buzzer_d, h = 9.0);

    // 8) DISP1 0.96" OLED Module (52, 26)
    color([0.1, 0.2, 0.55])
        translate([38.25, 12.25, 2.5]) cube([27.5, 27.5, 1.2]);
    color([0.05, 0.05, 0.08])
        translate([oled_cx - oled_win_w/2, oled_cy - oled_win_h/2, 3.7])
            cube([oled_win_w, oled_win_h, 1.8]);
    // 4-pin header at Y=38.5
    color([0.85, 0.7, 0.25])
        translate([48.2, 37.5, 0]) cube([7.6, 2.54, 7.5]);

    // 9) SW1 Tactile Button (76, 27.5)
    color([0.2, 0.2, 0.22])
        translate([btn_cx - 3.0, btn_cy - 3.0, 0]) cube([6.0, 6.0, 3.5]);
    color([0.85, 0.85, 0.88])
        translate([btn_cx, btn_cy, 3.5]) cylinder(d = 3.5, h = 2.5);

    // 10) L4 Bottom MCU & Buck Envelope (Z=-1.6 .. -4.6)
    color([0.15, 0.15, 0.15])
        translate([42.0, 12.0, -4.6]) cube([34.0, 32.0, 3.0]);
}

// Top-level dispatch

if (render_part == "bottom") {
    bottom_shell_clean();
} else if (render_part == "top") {
    top_shell();
} else if (render_part == "mount") {
    visor_dash_mount();
} else if (render_part == "button") {
    button_cap();
} else if (render_part == "pcb") {
    pcb_assembly_mockup();
} else if (render_part == "exploded") {
    translate([0, 0, -20]) visor_dash_mount();
    translate([0, 0, -10]) bottom_shell_clean();
    pcb_assembly_mockup();
    translate([0, 0,  16]) top_shell();
    translate([0, 0,  22]) button_cap();
} else {
    // "assembly"
    color([0.22, 0.24, 0.27, 0.90]) bottom_shell_clean();
    pcb_assembly_mockup();
    color([0.28, 0.30, 0.34, 0.65]) top_shell();
    color([0.85, 0.30, 0.15]) button_cap();
    color([0.18, 0.20, 0.22]) visor_dash_mount();
}
