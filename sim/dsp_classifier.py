"""20.000 kHz TDMA envelope DSP classifier and proximity alert state machine.

Mirrors firmware/tdma_dsp.c and firmware/alert_sm.c using scalar AD8318 envelope
readings only.
"""

from __future__ import annotations

import math
from collections import deque
from dataclasses import dataclass
from enum import IntEnum
from typing import Deque, List, Optional, Sequence, Tuple

from rf_signal_model import (
    ADC_MAX_COUNTS,
    ADC_SAMPLE_RATE_HZ,
    ADC_VREF_V,
    AD8318_REF_DBM,
    AD8318_SLOPE_V_PER_DB,
    AD8318_V_AT_REF_DBM,
    RF_PASSBAND_GAIN_DB,
)


# DSP Pipeline Constants (mirrored in firmware/tdma_dsp.h)
DSP_SAMPLE_RATE_HZ: float = ADC_SAMPLE_RATE_HZ  # 20,000 Hz
DSP_HOP_SAMPLES: int = 512  # 25.6 ms per DMA half-buffer tick
DSP_WINDOW_SAMPLES: int = 2048  # 102.4 ms analysis window (~1.8 TETRA frames)
DSP_DEGLITCH_WIN: int = 64  # 3.2 ms morphological opening (erode + dilate)

TETRA_F1_HZ: float = 17.647058823529413  # 1 / 56.667 ms frame rate
TETRA_F2_HZ: float = 35.294117647058826  # 2x harmonic
TETRA_F4_HZ: float = 70.588235294117650  # 4x slot rate (14.167 ms)

# Slot width acceptance windows (in samples at 20.000 kHz)
# 1-slot: 11.5 - 17.0 ms -> 230 - 340 samples
# 2-slot: 24.0 - 33.0 ms -> 480 - 660 samples
# 3-slot: 37.0 - 46.0 ms -> 740 - 920 samples
SLOT1_MIN_SAMPLES: int = 230
SLOT1_MAX_SAMPLES: int = 340
SLOT2_MIN_SAMPLES: int = 480
SLOT2_MAX_SAMPLES: int = 660
SLOT3_MIN_SAMPLES: int = 740
SLOT3_MAX_SAMPLES: int = 920
CW_CONTINUOUS_MIN_SAMPLES: int = 1040  # > 52 ms unbroken plateau without slot modulation

# Asymmetric noise-floor IIR tracking coefficients (per 25.6 ms DSP tick)
NF_TICK_ALPHA_DOWN: float = 0.30  # Fast drop onto guard dips / true floor
NF_TICK_ALPHA_UP: float = 0.025  # Slow upward drift (~1.0 s) on sustained CW carriers


class SensitivityMode(IntEnum):
    """User-selectable detection threshold above estimated noise floor."""

    HIGHWAY = 0  # +6 dB above NF_est
    URBAN = 1  # +12 dB above NF_est
    LOW = 2  # +20 dB above NF_est


MODE_THRESHOLD_DB = {
    SensitivityMode.HIGHWAY: 6.0,
    SensitivityMode.URBAN: 12.0,
    SensitivityMode.LOW: 20.0,
}


class AlertState(IntEnum):
    """High-level proximity alert state."""

    IDLE = 0
    LOW = 1  # AlertLevel 1-3 (Distant)
    MEDIUM = 2  # AlertLevel 4-6 (Approaching)
    HIGH = 3  # AlertLevel 7-8 (Immediate)


@dataclass(frozen=True)
class DspTickResult:
    """Output metrics from one 25.6 ms DSP hop."""

    tick_index: int
    time_s: float
    peak_dbm: float
    nf_dbm: float
    snr_db: float
    mod_rms_db: float
    spectral_ratio: float
    valid_burst_width: bool
    tdma_score: int  # 0..100
    tdma_detected: bool


@dataclass(frozen=True)
class AlertTickResult:
    """Combined DSP + Alert State Machine output at one 25.6 ms tick."""

    dsp: DspTickResult
    alert_level: int  # 0..8
    alert_state: AlertState
    muted: bool
    mode: SensitivityMode


def adc_to_dbm(adc_count: int) -> float:
    """Convert raw 12-bit PA0 ADC reading into input-referred dBm at SMA."""
    volts = (float(adc_count) / float(ADC_MAX_COUNTS)) * ADC_VREF_V
    det_dbm = AD8318_REF_DBM + (volts - AD8318_V_AT_REF_DBM) / AD8318_SLOPE_V_PER_DB
    return det_dbm - RF_PASSBAND_GAIN_DB


def morphological_opening(samples: Sequence[float], win: int = DSP_DEGLITCH_WIN) -> List[float]:
    """1D morphological opening: dilate(erode(samples, win), win).

    Completely removes positive impulse glitches narrower than `win` samples
    (e.g., < 3.2 ms ignition EMI spikes) while preserving flat-top TETRA bursts
    (>= 14.17 ms) at full amplitude and exact width.
    """
    n = len(samples)
    if n == 0 or win <= 1:
        return list(samples)

    # Sliding minimum (erode) via monotonic deque
    eroded = [0.0] * n
    dq_min: Deque[int] = deque()
    for i, val in enumerate(samples):
        while dq_min and samples[dq_min[-1]] >= val:
            dq_min.pop()
        dq_min.append(i)
        if dq_min[0] <= i - win:
            dq_min.popleft()
        eroded[i] = samples[dq_min[0]]

    # Sliding maximum (dilate) via monotonic deque (compensates half-window delay cleanly)
    opened = [0.0] * n
    dq_max: Deque[int] = deque()
    for i, val in enumerate(eroded):
        while dq_max and eroded[dq_max[-1]] <= val:
            dq_max.pop()
        dq_max.append(i)
        if dq_max[0] <= i - win:
            dq_max.popleft()
        opened[i] = eroded[dq_max[0]]

    return opened


def _goertzel_power(windowed_ac: Sequence[float], target_hz: float, fs_hz: float) -> float:
    """Compute Goertzel magnitude-squared |X(f)|^2 at exact target_hz."""
    omega = 2.0 * math.pi * target_hz / fs_hz
    coeff = 2.0 * math.cos(omega)
    q1 = 0.0
    q2 = 0.0
    for x in windowed_ac:
        q0 = coeff * q1 - q2 + x
        q2 = q1
        q1 = q0
    return max(0.0, q1 * q1 + q2 * q2 - coeff * q1 * q2)


def _is_valid_tetra_width(run_len: int) -> bool:
    """Return True if contiguous active burst length matches 1, 2, or 3 TETRA slots."""
    return (
        (SLOT1_MIN_SAMPLES <= run_len <= SLOT1_MAX_SAMPLES)
        or (SLOT2_MIN_SAMPLES <= run_len <= SLOT2_MAX_SAMPLES)
        or (SLOT3_MIN_SAMPLES <= run_len <= SLOT3_MAX_SAMPLES)
    )


def _analyze_burst_widths(
    deglitched: Sequence[float],
    gate_dbm: float,
) -> Tuple[bool, int]:
    """Measure interior active burst widths and maximum unbroken plateau length.

    Returns:
        (has_valid_slot_width, max_run_samples)
    """
    n = len(deglitched)
    has_valid_slot = False
    max_run = 0
    in_run = False
    run_start = 0

    for i, val in enumerate(deglitched):
        above = val >= gate_dbm
        if above and not in_run:
            in_run = True
            run_start = i
        elif not above and in_run:
            in_run = False
            run_len = i - run_start
            if run_len > max_run:
                max_run = run_len
            # Interior burst (not clipped by left window boundary i==0)
            if run_start > 0 and _is_valid_tetra_width(run_len):
                has_valid_slot = True

    if in_run:
        run_len = n - run_start
        if run_len > max_run:
            max_run = run_len
        if run_start > 0 and _is_valid_tetra_width(run_len):
            has_valid_slot = True

    return has_valid_slot, max_run


def _map_peak_dbm_to_level(peak_dbm: float) -> int:
    """Map detected peak input-referred dBm to AlertLevel 1..8 (ARCHITECTURE.md §4.3)."""
    if peak_dbm < -70.0:
        return 1
    if peak_dbm < -66.0:
        return 2
    if peak_dbm < -62.0:
        return 3
    if peak_dbm < -57.0:
        return 4
    if peak_dbm < -52.0:
        return 5
    if peak_dbm < -46.0:
        return 6
    if peak_dbm < -38.0:
        return 7
    return 8


def alert_level_to_state(level: int) -> AlertState:
    """Map AlertLevel 0..8 to AlertState IDLE/LOW/MEDIUM/HIGH."""
    if level <= 0:
        return AlertState.IDLE
    if level <= 3:
        return AlertState.LOW
    if level <= 6:
        return AlertState.MEDIUM
    return AlertState.HIGH


class TdmaDspProcessor:
    """Stateful 20.000 kHz passive TDMA envelope DSP processor."""

    def __init__(self, mode: SensitivityMode = SensitivityMode.HIGHWAY) -> None:
        self.mode = mode
        self._ring: Deque[float] = deque(maxlen=DSP_WINDOW_SAMPLES)
        self._nf_dbm: Optional[float] = None
        self._tick_count: int = 0
        self._hann: List[float] = [
            0.5 * (1.0 - math.cos((2.0 * math.pi * i) / (DSP_WINDOW_SAMPLES - 1)))
            for i in range(DSP_WINDOW_SAMPLES)
        ]
        self._hann_sq_sum: float = sum(w * w for w in self._hann)

    @property
    def nf_dbm(self) -> float:
        return self._nf_dbm if self._nf_dbm is not None else -103.2

    def push_hop(self, adc_hop: Sequence[int]) -> DspTickResult:
        """Ingest one 512-sample (25.6 ms) hop and run TDMA envelope classification."""
        self._tick_count += 1
        hop_dbm = [adc_to_dbm(c) for c in adc_hop]

        for sample_dbm in hop_dbm:
            self._ring.append(sample_dbm)

        if self._nf_dbm is None and hop_dbm:
            self._nf_dbm = min(hop_dbm)

        time_s = (self._tick_count * len(adc_hop)) / DSP_SAMPLE_RATE_HZ
        if len(self._ring) < DSP_WINDOW_SAMPLES:
            assert self._nf_dbm is not None
            return DspTickResult(
                tick_index=self._tick_count,
                time_s=time_s,
                peak_dbm=self._nf_dbm,
                nf_dbm=self._nf_dbm,
                snr_db=0.0,
                mod_rms_db=0.0,
                spectral_ratio=0.0,
                valid_burst_width=False,
                tdma_score=0,
                tdma_detected=False,
            )

        raw_win = list(self._ring)
        deglitched = morphological_opening(raw_win, DSP_DEGLITCH_WIN)

        # Ignore initial filter edge transient (first DEGLITCH_WIN samples)
        valid_slice = deglitched[DSP_DEGLITCH_WIN:]
        peak_dbm = max(valid_slice)
        win_floor_dbm = min(valid_slice)

        assert self._nf_dbm is not None
        if win_floor_dbm < self._nf_dbm:
            self._nf_dbm += NF_TICK_ALPHA_DOWN * (win_floor_dbm - self._nf_dbm)
        else:
            self._nf_dbm += NF_TICK_ALPHA_UP * (win_floor_dbm - self._nf_dbm)

        nf_dbm = self._nf_dbm
        snr_db = max(0.0, peak_dbm - nf_dbm)

        # Excess SNR above baseline (allow 2 dB margin below nf_dbm so guard dips aren't clipped)
        floor_ref = nf_dbm - 2.0
        excess = [max(0.0, v - floor_ref) for v in deglitched]
        mean_excess = sum(excess) / float(DSP_WINDOW_SAMPLES)

        windowed_ac = [(excess[i] - mean_excess) * self._hann[i] for i in range(DSP_WINDOW_SAMPLES)]
        e_ac = sum(y * y for y in windowed_ac)

        p17 = _goertzel_power(windowed_ac, TETRA_F1_HZ, DSP_SAMPLE_RATE_HZ)
        p35 = _goertzel_power(windowed_ac, TETRA_F2_HZ, DSP_SAMPLE_RATE_HZ)
        p70 = _goertzel_power(windowed_ac, TETRA_F4_HZ, DSP_SAMPLE_RATE_HZ)

        e_tdma = 2.0 * (p17 + p35 + p70) / float(DSP_WINDOW_SAMPLES)
        spectral_ratio = e_tdma / (e_ac + 1e-6)
        mod_rms_db = math.sqrt(e_tdma / max(self._hann_sq_sum, 1e-6))

        thresh_db = MODE_THRESHOLD_DB[self.mode]
        gate_dbm = nf_dbm + max(3.5, 0.5 * thresh_db)
        has_valid_slot, max_run = _analyze_burst_widths(deglitched, gate_dbm)

        # 4-slot continuous uplink with slot-guard dips exhibits 70.6 Hz slot-rate energy
        # across consecutive ~12.7 ms active slots (harmonic energy spreads into 141/212 Hz)
        p70_frac = (2.0 * p70 / float(DSP_WINDOW_SAMPLES)) / (e_ac + 1e-6)
        four_slot_valid = has_valid_slot and (p70_frac >= 0.05) and (mod_rms_db >= 1.2)

        # Reject unbroken flat CW carriers
        is_flat_cw = (max_run >= CW_CONTINUOUS_MIN_SAMPLES) and (mod_rms_db < 1.2) and not four_slot_valid
        valid_burst_width = (has_valid_slot or four_slot_valid) and not is_flat_cw

        snr_ok = snr_db >= thresh_db
        mod_ok = mod_rms_db >= 1.0
        spec_ok = (spectral_ratio >= 0.25) or four_slot_valid

        detected = snr_ok and mod_ok and spec_ok and valid_burst_width

        if detected:
            eff_ratio = max(spectral_ratio, p70_frac * 4.0 if four_slot_valid else 0.0)
            ratio_score = min(1.0, eff_ratio / 0.55) * 55.0
            snr_score = min(1.0, (snr_db - thresh_db + 3.0) / 18.0) * 45.0
            tdma_score = int(round(max(50.0, min(100.0, ratio_score + snr_score))))
        else:
            tdma_score = int(round(min(35.0, spectral_ratio * 40.0))) if (snr_ok and mod_ok) else 0

        return DspTickResult(
            tick_index=self._tick_count,
            time_s=time_s,
            peak_dbm=peak_dbm,
            nf_dbm=nf_dbm,
            snr_db=snr_db,
            mod_rms_db=mod_rms_db,
            spectral_ratio=spectral_ratio,
            valid_burst_width=valid_burst_width,
            tdma_score=tdma_score,
            tdma_detected=detected,
        )


class AlertStateMachine:
    """Hysteresis-based proximity alert state machine (150 ms attack, 2.5 s hold)."""

    def __init__(
        self,
        mode: SensitivityMode = SensitivityMode.HIGHWAY,
        attack_ticks: int = 3,  # 3 * 25.6 ms = 76.8 ms after window fill (~150 ms total)
        hold_ticks: int = 98,  # 98 * 25.6 ms = 2.51 s hold/decay
    ) -> None:
        self.mode = mode
        self.attack_ticks = attack_ticks
        self.hold_ticks = hold_ticks

        self._consec_hits: int = 0
        self._hold_counter: int = 0
        self._alert_level: int = 0
        self._held_peak_dbm: float = -120.0
        self._muted: bool = False

    @property
    def alert_level(self) -> int:
        return self._alert_level

    @property
    def muted(self) -> bool:
        return self._muted

    def toggle_mute(self) -> None:
        if self._alert_level > 0:
            self._muted = not self._muted

    def cycle_sensitivity(self) -> SensitivityMode:
        self.mode = SensitivityMode((int(self.mode) + 1) % 3)
        return self.mode

    def update(self, dsp: DspTickResult) -> AlertTickResult:
        if dsp.tdma_detected:
            self._consec_hits += 1
            if self._alert_level > 0 or self._consec_hits >= self.attack_ticks:
                new_level = _map_peak_dbm_to_level(dsp.peak_dbm)
                if new_level >= self._alert_level:
                    self._alert_level = new_level
                    self._held_peak_dbm = dsp.peak_dbm
                elif dsp.peak_dbm < (self._held_peak_dbm - 2.0):
                    # Smooth 2 dB hysteresis against rapid downward chatter
                    self._alert_level = max(new_level, self._alert_level - 1)
                    self._held_peak_dbm = dsp.peak_dbm
                self._hold_counter = self.hold_ticks
        else:
            self._consec_hits = 0
            if self._hold_counter > 0:
                self._hold_counter -= 1
                # Gradual decay near end of hold window
                if self._hold_counter == 0:
                    self._alert_level = 0
                    self._held_peak_dbm = -120.0
                    self._muted = False
                elif self._hold_counter < (self.hold_ticks // 4) and (self._hold_counter % 8 == 0):
                    if self._alert_level > 1:
                        self._alert_level -= 1

        return AlertTickResult(
            dsp=dsp,
            alert_level=self._alert_level,
            alert_state=alert_level_to_state(self._alert_level),
            muted=self._muted,
            mode=self.mode,
        )


def run_classifier(
    adc_samples: Sequence[int],
    mode: SensitivityMode = SensitivityMode.HIGHWAY,
) -> List[AlertTickResult]:
    """Run DSP + AlertStateMachine over an entire 20.000 kHz ADC sample stream."""
    dsp = TdmaDspProcessor(mode=mode)
    sm = AlertStateMachine(mode=mode)
    results: List[AlertTickResult] = []
    for start in range(0, len(adc_samples) - DSP_HOP_SAMPLES + 1, DSP_HOP_SAMPLES):
        hop = adc_samples[start : start + DSP_HOP_SAMPLES]
        dsp_res = dsp.push_hop(hop)
        results.append(sm.update(dsp_res))
    return results
