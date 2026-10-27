"""Automated unit test suite for passive RF envelope signal model & TDMA DSP classifier."""

import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from dsp_classifier import (
    AlertState,
    AlertStateMachine,
    SensitivityMode,
    TdmaDspProcessor,
    run_classifier,
)
from rf_signal_model import (
    BaseStationInterfererConfig,
    IgnitionInterfererConfig,
    LteInterfererConfig,
    PmrInterfererConfig,
    SimulationScenario,
    TetraEmitterConfig,
    automotive_path_loss_db,
    friis_path_loss_db,
    generate_adc_samples,
)


class TestRfPathLossAndModel(unittest.TestCase):
    def test_path_loss_checkpoints(self) -> None:
        los_200 = friis_path_loss_db(200.0)
        self.assertAlmostEqual(los_200, 70.1, delta=0.5)

        sub_500 = automotive_path_loss_db(500.0, environment="suburban")
        self.assertGreater(sub_500, 90.0)
        self.assertLess(sub_500, 102.0)

        sub_1000 = automotive_path_loss_db(1000.0, environment="suburban")
        self.assertGreater(sub_1000, sub_500)
        self.assertLess(sub_1000, 112.0)

    def test_ad8318_polarity(self) -> None:
        # AD8318 output voltage drops as RF power rises -> lower ADC count
        quiet = generate_adc_samples(SimulationScenario(duration_s=0.1, seed=1))
        loud = generate_adc_samples(
            SimulationScenario(
                duration_s=0.1,
                seed=1,
                tetra_emitters=[TetraEmitterConfig(distance_m=50.0, active_slots=4, environment="los")],
            )
        )
        self.assertLess(min(loud), min(quiet) - 500)


class TestDspDetectionAndRejection(unittest.TestCase):
    def test_pure_thermal_noise_no_false_alarms(self) -> None:
        adc = generate_adc_samples(SimulationScenario(duration_s=1.5, seed=10))
        res = run_classifier(adc, mode=SensitivityMode.HIGHWAY)
        self.assertTrue(all(r.alert_state == AlertState.IDLE for r in res))
        self.assertTrue(all(not r.dsp.tdma_detected for r in res))

    def test_range_grading_50m_to_800m(self) -> None:
        levels_by_dist = {}
        for dist_m in (50.0, 200.0, 500.0, 800.0):
            adc = generate_adc_samples(
                SimulationScenario(
                    duration_s=0.8,
                    seed=42,
                    tetra_emitters=[
                        TetraEmitterConfig(
                            distance_m=dist_m,
                            tx_erp_dbm=37.0,
                            active_slots=1,
                            environment="suburban",
                        )
                    ],
                )
            )
            res = run_classifier(adc, mode=SensitivityMode.HIGHWAY)
            max_level = max(r.alert_level for r in res)
            max_state = max(int(r.alert_state) for r in res)
            levels_by_dist[dist_m] = (max_level, AlertState(max_state))

        # 50 m and 200 m -> HIGH (Bar 7-8)
        self.assertEqual(levels_by_dist[50.0][1], AlertState.HIGH)
        self.assertGreaterEqual(levels_by_dist[200.0][0], 6)
        # 500 m -> MEDIUM (Bar 4-6)
        self.assertEqual(levels_by_dist[500.0][1], AlertState.MEDIUM)
        # 800 m -> detected (LOW or MEDIUM)
        self.assertGreaterEqual(levels_by_dist[800.0][0], 1)
        # Monotonic RSSI proximity grading
        self.assertGreaterEqual(levels_by_dist[50.0][0], levels_by_dist[200.0][0])
        self.assertGreaterEqual(levels_by_dist[200.0][0], levels_by_dist[500.0][0])
        self.assertGreaterEqual(levels_by_dist[500.0][0], levels_by_dist[800.0][0])

    def test_tetra_multi_slot_and_dmo_modes(self) -> None:
        for slots in (1, 2, 3, 4):
            adc = generate_adc_samples(
                SimulationScenario(
                    duration_s=0.8,
                    seed=7,
                    tetra_emitters=[
                        TetraEmitterConfig(distance_m=300.0, active_slots=slots, environment="suburban")
                    ],
                )
            )
            res = run_classifier(adc, mode=SensitivityMode.HIGHWAY)
            self.assertGreater(
                max(r.alert_level for r in res),
                0,
                f"Failed to detect {slots}-slot TETRA uplink",
            )

        # DMO periodic beacon (1 slot every 2 frames)
        adc_dmo = generate_adc_samples(
            SimulationScenario(
                duration_s=1.0,
                seed=8,
                tetra_emitters=[
                    TetraEmitterConfig(
                        distance_m=350.0,
                        active_slots=1,
                        dmo_mode=True,
                        dmo_beacon_period_frames=2,
                        environment="suburban",
                    )
                ],
            )
        )
        res_dmo = run_classifier(adc_dmo, mode=SensitivityMode.HIGHWAY)
        self.assertGreater(max(r.alert_level for r in res_dmo), 0)

    def test_reject_flat_cw_base_station_and_pmr(self) -> None:
        # Both attenuated 390-395 MHz tower AND strong unattenuated -60 dBm CW in-band carrier
        adc = generate_adc_samples(
            SimulationScenario(
                duration_s=1.5,
                seed=11,
                base_station=BaseStationInterfererConfig(sma_power_dbm=-20.0, in_band_cw_dbm=-60.0),
                pmr=PmrInterfererConfig(inband_power_dbm=-55.0, start_time_s=0.3),
            )
        )
        res = run_classifier(adc, mode=SensitivityMode.HIGHWAY)
        self.assertTrue(
            all(r.alert_state == AlertState.IDLE for r in res),
            "Flat CW tower / PMR carrier triggered a false alert",
        )

    def test_reject_ignition_impulse_spikes_even_at_tetra_rates(self) -> None:
        for rate_hz in (17.647, 35.294, 70.588, 120.0):
            adc = generate_adc_samples(
                SimulationScenario(
                    duration_s=1.2,
                    seed=15,
                    ignition=IgnitionInterfererConfig(
                        pulse_rate_hz=rate_hz,
                        pulse_width_s=0.0008,
                        peak_inband_dbm=-30.0,
                    ),
                )
            )
            res = run_classifier(adc, mode=SensitivityMode.HIGHWAY)
            self.assertTrue(
                all(r.alert_state == AlertState.IDLE for r in res),
                f"Ignition EMI at {rate_hz} Hz caused a false alert",
            )

    def test_reject_oob_lte_bursts(self) -> None:
        adc = generate_adc_samples(
            SimulationScenario(
                duration_s=1.2,
                seed=21,
                lte=LteInterfererConfig(sma_power_dbm=-5.0, burst_duty=0.5),
            )
        )
        res = run_classifier(adc, mode=SensitivityMode.HIGHWAY)
        self.assertTrue(all(r.alert_state == AlertState.IDLE for r in res))

    def test_detection_under_combined_interferers(self) -> None:
        adc = generate_adc_samples(
            SimulationScenario(
                duration_s=1.0,
                seed=99,
                tetra_emitters=[TetraEmitterConfig(distance_m=400.0, active_slots=1, environment="suburban")],
                base_station=BaseStationInterfererConfig(sma_power_dbm=-25.0),
                ignition=IgnitionInterfererConfig(pulse_rate_hz=45.0, pulse_width_s=0.0005, peak_inband_dbm=-35.0),
                lte=LteInterfererConfig(sma_power_dbm=-10.0),
            )
        )
        res = run_classifier(adc, mode=SensitivityMode.HIGHWAY)
        self.assertGreaterEqual(max(r.alert_level for r in res), 3)

    def test_detection_latency_and_hold_decay(self) -> None:
        # Emitter active from t = 0.20 s to t = 0.70 s; total 3.8 s to verify hold decay back to IDLE
        adc = generate_adc_samples(
            SimulationScenario(
                duration_s=3.8,
                seed=55,
                tetra_emitters=[
                    TetraEmitterConfig(
                        distance_m=250.0,
                        active_slots=1,
                        start_time_s=0.20,
                        end_time_s=0.70,
                        environment="suburban",
                    )
                ],
            )
        )
        res = run_classifier(adc, mode=SensitivityMode.HIGHWAY)
        active_times = [r.dsp.time_s for r in res if r.alert_level > 0]
        self.assertTrue(active_times, "Emitter was never detected")

        latency_s = active_times[0] - 0.20
        self.assertGreaterEqual(latency_s, 0.0)
        self.assertLessEqual(latency_s, 0.25, f"Detection latency too high: {latency_s:.3f} s")

        # Hold keeps alert active past t=0.70 s, then decays back to IDLE by t=3.8 s
        at_1_2s = [r for r in res if 1.15 <= r.dsp.time_s <= 1.25][0]
        self.assertGreater(at_1_2s.alert_level, 0)
        self.assertEqual(res[-1].alert_state, AlertState.IDLE)

    def test_sensitivity_modes_and_mute(self) -> None:
        # Weak distant signal (~850 m, ~ -67 dBm, ~ +36 dB above -103 dBm NF; let's test ~ +10 dB SNR via low ERP)
        adc = generate_adc_samples(
            SimulationScenario(
                duration_s=0.8,
                seed=77,
                tetra_emitters=[
                    TetraEmitterConfig(
                        distance_m=900.0,
                        tx_erp_dbm=20.0,  # ~ -88 dBm RX (~ +15 dB above -103 dBm NF)
                        active_slots=1,
                        environment="suburban",
                    )
                ],
            )
        )
        res_hwy = run_classifier(adc, mode=SensitivityMode.HIGHWAY)  # +6 dB
        res_low = run_classifier(adc, mode=SensitivityMode.LOW)  # +20 dB
        self.assertGreater(max(r.alert_level for r in res_hwy), 0)
        self.assertEqual(max(r.alert_level for r in res_low), 0)

        # Verify mute toggle behavior
        dsp = TdmaDspProcessor(mode=SensitivityMode.HIGHWAY)
        sm = AlertStateMachine(mode=SensitivityMode.HIGHWAY)
        for i in range(0, len(adc) - 512 + 1, 512):
            out = sm.update(dsp.push_hop(adc[i : i + 512]))
            if out.alert_level > 0 and not sm.muted:
                sm.toggle_mute()
        self.assertTrue(sm.muted)


if __name__ == "__main__":
    unittest.main()
