"""Passive RF envelope signal model for 380-385 MHz Airwave TETRA bursts.

Models only scalar RF power (dBm), path loss, front-end filtering, AD8318
log-detector voltage, and 20 kHz ADC samples (no modulation or protocol bits).
"""

from __future__ import annotations

import math
import random
from dataclasses import dataclass, field
from typing import List, Optional, Sequence


# Physical & RF front-end constants
SPEED_OF_LIGHT_MPS: float = 299_792_458.0
TETRA_UPLINK_CENTER_HZ: float = 382.5e6
TETRA_WAVELENGTH_M: float = SPEED_OF_LIGHT_MPS / TETRA_UPLINK_CENTER_HZ

# TETRA TDMA Timing Structure
TETRA_FRAME_S: float = 0.056666666666666664  # 56.67 ms (17.647 Hz)
TETRA_FRAME_RATE_HZ: float = 1.0 / TETRA_FRAME_S  # ~17.647 Hz
TETRA_SLOTS_PER_FRAME: int = 4
TETRA_SLOT_S: float = TETRA_FRAME_S / TETRA_SLOTS_PER_FRAME  # 14.167 ms
TETRA_SLOT_RATE_HZ: float = 1.0 / TETRA_SLOT_S  # ~70.588 Hz
TETRA_GUARD_S: float = 0.0006  # 0.6 ms inter-slot guard interval (zero TX power)
TETRA_RAMP_S: float = 0.0005  # 0.5 ms power ramp-up / ramp-down edges

# Receiver Front-End & AD8318 Envelope Detector Parameters
ADC_SAMPLE_RATE_HZ: float = 20_000.0
OVERSAMPLE_FACTOR: int = 5  # 100 kHz internal physics grid -> 4.5 kHz video LPF -> 20 kHz ADC
VIDEO_LPF_FC_HZ: float = 4_500.0

RF_PASSBAND_GAIN_DB: float = 31.7  # SAW1(-2.5)+LNA1(+19)+SAW2(-2.5)+LNA2(+19)+LPF(-1)+ESD(-0.3)
RF_NOISE_FLOOR_INPUT_DBM: float = -103.2  # -107.0 dBm (5 MHz) + 3.8 dB NF_sys
LNA2_COMPRESSION_INPUT_DBM: float = -27.0  # Soft compression onset at SMA input
BS_DOWNLINK_REJECTION_DB: float = 52.0  # >= 50 dB rejection at 390-395 MHz
LTE_OOB_REJECTION_DB: float = 72.0  # >= 70 dB rejection at 700/800/1800/2100 MHz

AD8318_SLOPE_V_PER_DB: float = -0.0245  # Negative dBm/V slope
AD8318_REF_DBM: float = -65.0
AD8318_V_AT_REF_DBM: float = 2.100  # ~2.10 V at -65 dBm at detector input
AD8318_V_MIN: float = 0.350  # Saturated high-RF clamp
AD8318_V_MAX: float = 2.250  # Detector noise-floor ceiling (~-71 dBm)

ADC_VREF_V: float = 3.000
ADC_MAX_COUNTS: int = 4095


@dataclass(frozen=True)
class TetraEmitterConfig:
    """Configuration for a nearby Airwave TETRA mobile/DMO transmitter."""

    distance_m: float = 300.0
    tx_erp_dbm: float = 37.0  # +30..+40 dBm (vehicle 3-10 W ERP)
    active_slots: int = 1  # 1, 2, 3, or 4 slots per 56.67 ms frame
    dmo_mode: bool = False  # Direct Mode Operation (periodic 1-slot/2-slot beacons)
    dmo_beacon_period_frames: int = 1  # Every frame during active TX, or >=2 for periodic beacon
    environment: str = "suburban"  # "los", "suburban", "urban"
    h_tx_m: float = 1.6
    h_rx_m: float = 1.2
    shadow_sigma_db: float = 0.0
    start_time_s: float = 0.0
    end_time_s: Optional[float] = None


@dataclass(frozen=True)
class BaseStationInterfererConfig:
    """Continuous 390-395 MHz Airwave base-station downlink leakage (constant envelope)."""

    sma_power_dbm: float = -25.0  # Strong nearby tower at SMA before SAW filters
    rejection_db: float = BS_DOWNLINK_REJECTION_DB
    in_band_cw_dbm: Optional[float] = None  # Optional direct in-band CW tone override


@dataclass(frozen=True)
class IgnitionInterfererConfig:
    """Automotive ignition / alternator impulse EMI spikes."""

    pulse_rate_hz: float = 35.3  # e.g. ~1060 RPM 4-cyl = 35.3 Hz, or 17.65 Hz at ~530 RPM
    pulse_width_s: float = 0.0004  # 0.4 ms sharp EMI glitch
    peak_inband_dbm: float = -35.0  # High peak impulse power
    jitter_s: float = 0.0005


@dataclass(frozen=True)
class LteInterfererConfig:
    """Out-of-band commercial LTE / ESN Band 20/28 burst interferer."""

    sma_power_dbm: float = -10.0  # Very strong adjacent phone inside cabin
    rejection_db: float = LTE_OOB_REJECTION_DB
    burst_duty: float = 0.4


@dataclass(frozen=True)
class PmrInterfererConfig:
    """Continuous/unpulsed commercial PMR carrier (non-TDMA constant envelope)."""

    inband_power_dbm: float = -65.0
    start_time_s: float = 0.0
    end_time_s: Optional[float] = None


@dataclass
class SimulationScenario:
    """Complete RF scenario for generating 20.000 kHz ADC samples."""

    duration_s: float = 1.0
    seed: int = 42
    tetra_emitters: List[TetraEmitterConfig] = field(default_factory=list)
    base_station: Optional[BaseStationInterfererConfig] = None
    ignition: Optional[IgnitionInterfererConfig] = None
    lte: Optional[LteInterfererConfig] = None
    pmr: Optional[PmrInterfererConfig] = None
    noise_floor_dbm: float = RF_NOISE_FLOOR_INPUT_DBM
    noise_std_db: float = 1.2


def friis_path_loss_db(distance_m: float, freq_hz: float = TETRA_UPLINK_CENTER_HZ) -> float:
    """Free-space path loss (dB) at distance_m (clamped >= 1 m)."""
    d = max(1.0, float(distance_m))
    wavelength = SPEED_OF_LIGHT_MPS / freq_hz
    return 20.0 * math.log10(4.0 * math.pi * d / wavelength)


def automotive_path_loss_db(
    distance_m: float,
    environment: str = "suburban",
    h_tx_m: float = 1.6,
    h_rx_m: float = 1.2,
    shadow_db: float = 0.0,
) -> float:
    """Automotive VHF/UHF path-loss model combining Friis, two-ray ground reflection, and clutter.

    Matches link-budget checkpoints in ARCHITECTURE.md §4.3:
        - 200 m LoS: ~70.1 dB
        - 500 m suburban: ~96 dB
        - 1000 m suburban: ~106 dB
    """
    d = max(1.0, float(distance_m))
    fspl = friis_path_loss_db(d)

    # Two-ray ground reflection excess beyond breakpoint with smooth ground-reflection blend
    d_break = (4.0 * h_tx_m * h_rx_m) / TETRA_WAVELENGTH_M
    if d > d_break:
        two_ray_excess = 3.0 * math.log10(d / max(d_break, 1.0))
        two_ray_excess = min(two_ray_excess, 5.5)
    else:
        two_ray_excess = 0.0

    env = environment.lower()
    if env == "los":
        clutter_db = 0.0
    elif env == "suburban":
        # Calibrated to ARCHITECTURE.md §4.3: ~96 dB total at 500 m, ~106 dB at 1000 m
        clutter_db = 18.0 * (1.0 - math.exp(-d / 380.0))
    elif env == "urban":
        clutter_db = 26.0 * (1.0 - math.exp(-d / 300.0))
    else:
        raise ValueError(f"Unknown environment: {environment!r}")

    return fspl + two_ray_excess + clutter_db + shadow_db


def dbm_to_mw(dbm: float) -> float:
    """Convert power in dBm to milliwatts."""
    return 10.0 ** (dbm / 10.0)


def mw_to_dbm(mw: float) -> float:
    """Convert power in milliwatts to dBm."""
    return 10.0 * math.log10(max(mw, 1e-16))


def sma_to_ad8318_dbm(sma_power_dbm: float) -> float:
    """Apply RF chain gain (+31.7 dB) and LNA2 soft compression above -27 dBm."""
    if sma_power_dbm <= LNA2_COMPRESSION_INPUT_DBM:
        return sma_power_dbm + RF_PASSBAND_GAIN_DB
    # Soft 1 dB/tanh saturation toward ~+8 dBm at AD8318 input
    excess = sma_power_dbm - LNA2_COMPRESSION_INPUT_DBM
    compressed_excess = 12.0 * math.tanh(excess / 12.0)
    return (LNA2_COMPRESSION_INPUT_DBM + RF_PASSBAND_GAIN_DB) + compressed_excess


def ad8318_dbm_to_volts(det_power_dbm: float) -> float:
    """Convert power at AD8318 input (dBm) to buffered PA0 analog voltage (V)."""
    v = AD8318_V_AT_REF_DBM + AD8318_SLOPE_V_PER_DB * (det_power_dbm - AD8318_REF_DBM)
    if v < AD8318_V_MIN:
        return AD8318_V_MIN
    if v > AD8318_V_MAX:
        return AD8318_V_MAX
    return v


def volts_to_adc_counts(volts: float) -> int:
    """Quantize PA0 analog voltage (0..3.0 V) into 12-bit ADC counts (0..4095)."""
    counts = round((volts / ADC_VREF_V) * ADC_MAX_COUNTS)
    return max(0, min(ADC_MAX_COUNTS, counts))


def adc_counts_to_input_dbm(counts: int) -> float:
    """Inverse transfer function matching embedded firmware calibration."""
    volts = (float(counts) / float(ADC_MAX_COUNTS)) * ADC_VREF_V
    det_dbm = AD8318_REF_DBM + (volts - AD8318_V_AT_REF_DBM) / AD8318_SLOPE_V_PER_DB
    return det_dbm - RF_PASSBAND_GAIN_DB


def _tetra_slot_envelope_linear(
    t_s: float,
    cfg: TetraEmitterConfig,
) -> float:
    """Return normalized linear power envelope [0.0..1.0] of a TETRA TDMA burst at time t_s."""
    if t_s < cfg.start_time_s:
        return 0.0
    if cfg.end_time_s is not None and t_s > cfg.end_time_s:
        return 0.0

    frame_idx = int(t_s // TETRA_FRAME_S)
    if cfg.dmo_mode and cfg.dmo_beacon_period_frames > 1:
        if (frame_idx % cfg.dmo_beacon_period_frames) != 0:
            return 0.0

    t_in_frame = t_s - frame_idx * TETRA_FRAME_S
    active_slots = max(1, min(4, cfg.active_slots))
    active_end = active_slots * TETRA_SLOT_S

    if t_in_frame >= active_end:
        return 0.0

    # Within an active slot, model guard interval + 0.5 ms raised-cosine ramps at boundaries
    slot_idx = int(t_in_frame // TETRA_SLOT_S)
    t_in_slot = t_in_frame - slot_idx * TETRA_SLOT_S
    half_guard = 0.5 * TETRA_GUARD_S
    ramp = TETRA_RAMP_S

    if t_in_slot < half_guard or t_in_slot > (TETRA_SLOT_S - half_guard):
        return 0.0
    if t_in_slot < (half_guard + ramp):
        phase = (t_in_slot - half_guard) / ramp
        return 0.5 * (1.0 - math.cos(math.pi * phase))
    if t_in_slot > (TETRA_SLOT_S - half_guard - ramp):
        phase = (TETRA_SLOT_S - half_guard - t_in_slot) / ramp
        return 0.5 * (1.0 - math.cos(math.pi * phase))
    return 1.0


def generate_adc_samples(scenario: SimulationScenario) -> List[int]:
    """Generate 20.000 kHz 12-bit ADC samples for the given RF scenario.

    Physics run on a 100 kHz oversampled grid through a 4.5 kHz single-pole RC
    video anti-aliasing filter before decimation to 20.000 kHz.
    """
    rng = random.Random(scenario.seed)
    n_adc = max(1, int(round(scenario.duration_s * ADC_SAMPLE_RATE_HZ)))
    fs_sim = ADC_SAMPLE_RATE_HZ * OVERSAMPLE_FACTOR
    dt_sim = 1.0 / fs_sim

    # Single-pole RC LPF coefficient at 100 kHz
    alpha_lpf = 1.0 - math.exp(-2.0 * math.pi * VIDEO_LPF_FC_HZ * dt_sim)

    # Precompute emitter received peak power (mW) at SMA input
    emitter_peaks_mw: List[float] = []
    for em in scenario.tetra_emitters:
        shadow = rng.gauss(0.0, em.shadow_sigma_db) if em.shadow_sigma_db > 0.0 else 0.0
        pl_db = automotive_path_loss_db(
            em.distance_m,
            environment=em.environment,
            h_tx_m=em.h_tx_m,
            h_rx_m=em.h_rx_m,
            shadow_db=shadow,
        )
        rx_dbm = em.tx_erp_dbm - pl_db
        emitter_peaks_mw.append(dbm_to_mw(rx_dbm))

    # Base station / PMR constant-envelope powers (mW)
    bs_mw = 0.0
    if scenario.base_station is not None:
        if scenario.base_station.in_band_cw_dbm is not None:
            bs_mw = dbm_to_mw(scenario.base_station.in_band_cw_dbm)
        else:
            bs_eff_dbm = scenario.base_station.sma_power_dbm - scenario.base_station.rejection_db
            bs_mw = dbm_to_mw(bs_eff_dbm)

    pmr_mw = 0.0
    if scenario.pmr is not None:
        pmr_mw = dbm_to_mw(scenario.pmr.inband_power_dbm)

    # LTE out-of-band power (mW)
    lte_mw = 0.0
    if scenario.lte is not None:
        lte_eff_dbm = scenario.lte.sma_power_dbm - scenario.lte.rejection_db
        lte_mw = dbm_to_mw(lte_eff_dbm)

    # Precompute ignition spike timestamps if enabled
    ign_events: List[float] = []
    if scenario.ignition is not None and scenario.ignition.pulse_rate_hz > 0.0:
        period = 1.0 / scenario.ignition.pulse_rate_hz
        t_ev = period * 0.3
        while t_ev < scenario.duration_s:
            jitter = rng.uniform(-scenario.ignition.jitter_s, scenario.ignition.jitter_s)
            ign_events.append(max(0.0, t_ev + jitter))
            t_ev += period
    ign_peak_mw = dbm_to_mw(scenario.ignition.peak_inband_dbm) if scenario.ignition else 0.0
    ign_width = scenario.ignition.pulse_width_s if scenario.ignition else 0.0
    ign_idx = 0

    # Initialize RC filter at quiescent thermal noise floor
    init_det_dbm = sma_to_ad8318_dbm(scenario.noise_floor_dbm)
    v_lpf = ad8318_dbm_to_volts(init_det_dbm)

    adc_samples: List[int] = []
    for k in range(n_adc):
        for m in range(OVERSAMPLE_FACTOR):
            t_s = (k * OVERSAMPLE_FACTOR + m) * dt_sim

            # Thermal noise with realistic envelope jitter
            nf_sample_dbm = scenario.noise_floor_dbm + rng.gauss(0.0, scenario.noise_std_db)
            total_mw = dbm_to_mw(nf_sample_dbm) + bs_mw

            if pmr_mw > 0.0 and scenario.pmr is not None:
                in_win = t_s >= scenario.pmr.start_time_s and (
                    scenario.pmr.end_time_s is None or t_s <= scenario.pmr.end_time_s
                )
                if in_win:
                    total_mw += pmr_mw

            # LTE 1 ms TTI / 10 ms frame burst (heavily attenuated by >= 70 dB)
            if lte_mw > 0.0 and scenario.lte is not None:
                t_mod = t_s % 0.010
                if t_mod < (0.010 * scenario.lte.burst_duty):
                    total_mw += lte_mw

            # Ignition impulse spikes
            if ign_events:
                while ign_idx < len(ign_events) and t_s > ign_events[ign_idx] + ign_width:
                    ign_idx += 1
                if ign_idx < len(ign_events):
                    t0 = ign_events[ign_idx]
                    if t0 <= t_s <= t0 + ign_width:
                        total_mw += ign_peak_mw

            # TETRA mobile / DMO emitters
            for em, peak_mw in zip(scenario.tetra_emitters, emitter_peaks_mw):
                env = _tetra_slot_envelope_linear(t_s, em)
                if env > 0.0:
                    total_mw += peak_mw * env

            sma_dbm = mw_to_dbm(total_mw)
            det_dbm = sma_to_ad8318_dbm(sma_dbm)
            v_raw = ad8318_dbm_to_volts(det_dbm)
            v_lpf += alpha_lpf * (v_raw - v_lpf)

        adc_samples.append(volts_to_adc_counts(v_lpf))

    return adc_samples
