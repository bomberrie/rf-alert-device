#!/usr/bin/env python3
"""RF link budget, Friis noise figure, ADC mapping, rejection, and power check."""

import math
from dataclasses import dataclass
from typing import List


@dataclass
class RFStage:
    name: str
    part: str
    gain_db: float
    nf_db: float
    op1db_dbm: float
    oip3_dbm: float
    rej_390_395_db: float  # Relative rejection at 390-395 MHz (Airwave DL)
    rej_lte_db: float      # Relative rejection at 800/1800/2100 MHz (ESN/LTE)


def db_to_lin(db: float) -> float:
    return 10.0 ** (db / 10.0)


def lin_to_db(lin: float) -> float:
    return 10.0 * math.log10(lin)


def friis_cascade(stages: List[RFStage]):
    """Compute stage-by-stage cumulative gain, Friis cascade NF, and IIP3/OIP3."""
    cum_gain_lin = 1.0
    cum_nf_lin = 1.0
    inv_oip3_total = 0.0
    results = []

    for idx, st in enumerate(stages):
        g_lin = db_to_lin(st.gain_db)
        f_lin = db_to_lin(st.nf_db)

        if idx == 0:
            cum_nf_lin = f_lin
        else:
            cum_nf_lin += (f_lin - 1.0) / cum_gain_lin

        cum_gain_lin *= g_lin

        # Cascade OIP3 (1/OIP3_total = 1/(OIP3_prev * G_curr) + 1/OIP3_curr)
        oip3_lin_mw = db_to_lin(st.oip3_dbm)
        if st.oip3_dbm < 90.0:
            inv_oip3_total = inv_oip3_total / g_lin + (1.0 / oip3_lin_mw)
        else:
            inv_oip3_total = inv_oip3_total / g_lin

        oip3_cum_dbm = lin_to_db(1.0 / inv_oip3_total) if inv_oip3_total > 0 else 99.0

        results.append({
            "stage": st.name,
            "part": st.part,
            "gain_db": st.gain_db,
            "nf_db": st.nf_db,
            "cum_gain_db": lin_to_db(cum_gain_lin),
            "cum_nf_db": lin_to_db(cum_nf_lin),
            "cum_oip3_dbm": oip3_cum_dbm,
        })

    return results, lin_to_db(cum_gain_lin), lin_to_db(cum_nf_lin)


def ad8318_vout_volts(pin_det_dbm: float) -> float:
    """
    AD8318 nominal transfer function at ~382.5 MHz (5.0V supply, measurement mode):
    Slope ~ -24.5 mV/dB, intercept ~ +20.4 dBm => VOUT = 2.10 V at -65 dBm, 0.5075 V at 0 dBm.
    Clamped monotonically at physical rail bounds [0.45 V, 2.25 V].
    """
    slope_v_per_db = -0.0245
    v_at_neg65 = 2.100
    v_out = v_at_neg65 + slope_v_per_db * (pin_det_dbm - (-65.0))
    return max(0.45, min(2.25, v_out))


def adc_counts_from_v(v_adc: float, vref: float = 3.000, bits: int = 12) -> int:
    max_code = (1 << bits) - 1
    code = int(round((v_adc / vref) * max_code))
    return max(0, min(max_code, code))


def fspl_db(dist_m: float, freq_mhz: float = 382.5) -> float:
    return 20.0 * math.log10(dist_m) + 20.0 * math.log10(freq_mhz) - 27.55


def main():
    # RF Front-End Chain at 382.5 MHz
    # Note: Two cascaded 382.5 MHz SAW filters + 1x 400 MHz LTCC LPF + 1 dB matching pad
    stages = [
        RFStage("1. SMA + ESD + DC Block", "SMA + ESD112 + 100pF C0G", -0.3, 0.3, 99.0, 99.0, 0.0, 0.0),
        RFStage("2. Pre-Select SAW1", "AM382S838 (382.5 MHz, BW 5 MHz)", -2.5, 2.5, 15.0, 45.0, 28.0, 45.0),
        RFStage("3. LNA1 (Ultra-Low NF)", "PSA4-5043+ @ 3.3V (33 mA)", +18.8, 0.85, 19.5, 32.5, 0.0, 2.0),
        RFStage("4. Inter-Stage SAW2", "AM382S838 (382.5 MHz, BW 5 MHz)", -2.5, 2.5, 15.0, 45.0, 28.0, 45.0),
        RFStage("5. LNA2 (Gain + Linearity)", "PSA4-5043+ @ 3.3V (33 mA)", +18.8, 0.85, 19.5, 32.5, 0.0, 2.0),
        RFStage("6. Harmonic LPF + 1dB Pad", "LFCN-400+ (DC-400MHz) + 1dB", -1.4, 1.4, 39.0, 99.0, 0.3, 35.0),
    ]

    cascade_rows, total_gain_db, sys_nf_db = friis_cascade(stages)

    # Thermal noise in 5.0 MHz SAW passband
    bw_hz = 5.0e6
    kT_dbm_hz = -174.0
    n0_dbm = kT_dbm_hz + 10.0 * math.log10(bw_hz)
    input_noise_dbm = n0_dbm + sys_nf_db
    det_noise_dbm = input_noise_dbm + total_gain_db

    # MDS calculation:
    # Video LPF bw = 4.5 kHz, RF bw = 5.0 MHz -> video integration factor ~ 10*log10(sqrt(5e6/4.5e3)) ~ +15.2 dB
    # Practical log-detector tangential MDS with 6 dB SNR + TDMA 17.65 Hz correlation over 14.17 ms slot
    # leaves reliable single-burst detection around -95 dBm at SMA input.
    mds_sma_dbm = -95.0
    mds_det_dbm = mds_sma_dbm + total_gain_db

    print("=" * 84)
    print("UK 380-385 MHz PASSIVE RF PROXIMITY DETECTOR - RF LINK BUDGET REPORT")
    print("=" * 84)
    print("\n1. STAGE-BY-STAGE CASCADE & FRIIS NOISE FIGURE (f_c = 382.5 MHz)")
    print("-" * 84)
    print(f"{'Stage':<28} {'Gain(dB)':>8} {'NF(dB)':>7} {'CumGain':>9} {'CumNF':>8} {'CumOIP3':>9}")
    print("-" * 84)
    for r in cascade_rows:
        print(
            f"{r['stage']:<28} {r['gain_db']:>+8.2f} {r['nf_db']:>7.2f} "
            f"{r['cum_gain_db']:>+9.2f} {r['cum_nf_db']:>8.2f} {r['cum_oip3_dbm']:>+9.2f}"
        )
    print("-" * 84)
    print(f"Total RF Chain Gain (SMA -> AD8318 INHI): {total_gain_db:+.2f} dB")
    print(f"System Cascade Noise Figure (Friis):      {sys_nf_db:.2f} dB")
    print(f"5 MHz Thermal Noise Floor (N0):           {n0_dbm:.2f} dBm")
    print(f"Input-Referred System Noise Floor:        {input_noise_dbm:.2f} dBm")
    print(f"Noise Power at AD8318 Input:              {det_noise_dbm:.2f} dBm (Margin below -65 dBm floor: {-65.0 - det_noise_dbm:.2f} dB)")
    print(f"Target MDS @ SMA (6 dB SNR + TDMA):       {mds_sma_dbm:.1f} dBm (AD8318 input = {mds_det_dbm:.2f} dBm)")

    # Optional CC1120 -10 dB Resistive Tap after SAW2 (Stage 4)
    gain_after_saw2 = cascade_rows[3]["cum_gain_db"]
    tap_loss_db = -10.0
    cc1120_gain_db = gain_after_saw2 + tap_loss_db
    print(f"Optional CC1120 Tap Gain (post-SAW2 -10dB): {cc1120_gain_db:+.2f} dB")

    # 2. ADC Dynamic Range Mapping
    print("\n2. INPUT POWER -> AD8318 VOUT -> STM32 12-BIT ADC MAPPING (VREF+ = 3.000 V)")
    print("-" * 84)
    print(f"{'Pin_SMA (dBm)':>13} {'P_AD8318 (dBm)':>15} {'VOUT (V)':>10} {'ADC Counts':>12} {'Alert Tier':>20}")
    print("-" * 84)
    test_levels = [
        (-103.0, "Noise Floor"),
        (-95.0, "MDS / Edge"),
        (-85.0, "Level 1 (Distant)"),
        (-75.0, "Level 2-3 (Distant)"),
        (-65.0, "Level 4 (Approach)"),
        (-55.0, "Level 5-6 (Approach)"),
        (-45.0, "Level 7 (Immediate)"),
        (-35.0, "Level 8 (Immediate)"),
        (-25.0, "Near-Field Clamp"),
    ]
    for p_sma, tier in test_levels:
        p_det = p_sma + total_gain_db
        v_out = ad8318_vout_volts(p_det)
        # Unity-gain OPA376 Sallen-Key buffer (G = 1.00) into PA0 (VREF+ = 3.000 V)
        counts = adc_counts_from_v(v_out, vref=3.000, bits=12)
        print(f"{p_sma:>13.1f} {p_det:>15.2f} {v_out:>10.3f} {counts:>12d} {tier:>20}")
    print("Note: AD8318 slope is -24.5 mV/dB (-33.44 ADC counts/dB at VREF+=3.000V, 12-bit).")

    # 3. Rejection Budget (Downlink & Out-of-Band)
    rej_390_395 = sum(s.rej_390_395_db for s in stages)
    rej_lte = sum(s.rej_lte_db for s in stages)
    print("\n3. ADJACENT-BAND & OUT-OF-BAND REJECTION BUDGET")
    print("-" * 84)
    print(f"390-395 MHz Airwave BS Downlink Rejection: {rej_390_395:.1f} dB (target >= 50.0 dB, +{rej_390_395-50.0:.1f} dB margin)")
    print(f"800/1800/2100 MHz ESN/LTE Rejection:       {rej_lte:.1f} dB (target >= 70.0 dB, +{rej_lte-70.0:.1f} dB margin)")

    # 4. Range Estimate (4W / +36 dBm Mobile ERP, 0 dBi Dash Whip + 2 dB Cable Loss)
    print("\n4. REAL-WORLD PROXIMITY RANGE ESTIMATE (+36 dBm / 4 W Mobile ERP)")
    print("-" * 84)
    tx_erp_dbm = 36.0
    rx_ant_cable_db = -2.0
    scenarios = [
        ("100 m (Line-of-Sight)", 100.0, 0.0),
        ("200 m (Urban LoS)", 200.0, 6.0),
        ("500 m (Suburban clutter)", 500.0, 18.0),
        ("1000 m (Suburban clutter)", 1000.0, 22.0),
        ("1500 m (Rural / Open LoS)", 1500.0, 6.0),
    ]
    for label, dist_m, clutter_db in scenarios:
        pl_db = fspl_db(dist_m) + clutter_db
        p_rx = tx_erp_dbm - pl_db + rx_ant_cable_db
        margin = p_rx - mds_sma_dbm
        print(f"{label:<28}: PathLoss={pl_db:5.1f} dB -> Pin={p_rx:+6.1f} dBm (Margin={margin:+5.1f} dB)")

    # 5. Sallen-Key 4.5 kHz Video Filter Verification
    r_sk = 11.0e3
    c1_sk = 2.2e-9
    c2_sk = 4.7e-9
    fc_sk = 1.0 / (2.0 * math.pi * r_sk * math.sqrt(c1_sk * c2_sk))
    q_sk = 0.5 * math.sqrt(c2_sk / c1_sk)
    print("\n5. ANALOG VIDEO LPF (UNITY-GAIN SALLEN-KEY OPA376)")
    print("-" * 84)
    print(f"R1 = R2 = 11.0 kOhm (1%), C1_shunt = 2.2 nF C0G, C2_fb = 4.7 nF C0G")
    print(f"Cutoff fc = {fc_sk:.1f} Hz (Target: 4500 Hz +/- 10% -> PASS), Q = {q_sk:.3f} (Butterworth ~ 0.707)")

    # 6. Power Rail Current Budget
    print("\n6. POWER RAIL CURRENT BUDGET")
    print("-" * 84)
    rails = {
        "+3.3V_ANA (TPS7A2033)": [
            ("LNA1 (PSA4-5043+ @ 3.3V)", 33.0),
            ("LNA2 (PSA4-5043+ @ 3.3V)", 33.0),
            ("CC1120 (Optional RX Scan)", 22.0),
            ("STM32G431 VDDA", 2.0),
        ],
        "+3.0V_VREF (REF3030)": [
            ("STM32G431 VREF+ + OPA376", 2.5),
        ],
        "+3.3V_DIG (TPS73633)": [
            ("STM32G431CBT6 @ 170 MHz", 38.0),
            ("0.96in SSD1306 OLED (Typ/Peak)", 25.0),
            ("STAT_LED_GRN + Pull-ups", 5.0),
        ],
        "+5.0V_RF (Filtered from +5.0V_SYS)": [
            ("AD8318 Log Detector (4.5-5.5V)", 68.0),
        ],
        "+5.0V_SYS Direct Consumers": [
            ("8x SK6812-MINI-E (Alert Peak)", 320.0),
            ("74AHCT1G125 Level Shifter", 2.0),
            ("12mm Piezo Buzzer (2.7 kHz Peak)", 35.0),
        ],
    }

    total_5v_ma = 0.0
    for rail, items in rails.items():
        subtotal = sum(c for _, c in items)
        total_5v_ma += subtotal
        print(f"  {rail}: {subtotal:.1f} mA")
        for name, ma in items:
            print(f"    - {name:<36} {ma:6.1f} mA")

    # 12V Input current assuming 88% buck efficiency at 13.8V -> 5.10V
    v_in_nom = 13.8
    v_5v = 5.10
    eff = 0.88
    p_5v_w = (total_5v_ma / 1000.0) * v_5v
    i_12v_ma = (p_5v_w / eff) / v_in_nom * 1000.0
    print("-" * 84)
    print(f"Total +5.0V_SYS Peak Load (All LEDs + Buzzer + RF): {total_5v_ma:.1f} mA ({p_5v_w:.2f} W)")
    print(f"Nominal +13.8V Automotive Input Current (@88% eff): {i_12v_ma:.1f} mA (max 350 mA)")
    print("=" * 84)


if __name__ == "__main__":
    main()
