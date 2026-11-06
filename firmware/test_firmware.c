/**
 * @file test_firmware.c
 * @brief Host unit test suite for STM32G431 passive RF DSP & Alert State Machine.
 *
 * Compiled with: gcc -std=c11 -Wall -Wextra -Werror
 */

#include "alert_sm.h"
#include "hal_pins.h"
#include "tdma_dsp.h"

#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* Deterministic LCG PRNG for repeatable host tests */
static uint32_t g_rng = 0x12345678UL;
static float rand_uniform(void)
{
    g_rng = g_rng * 1664525UL + 1013904223UL;
    return (float)(g_rng >> 8) / (float)(1UL << 24);
}

static float rand_noise_db(float std_db)
{
    /* Sum of 6 uniforms -> approximate Gaussian mean 0, std 1 */
    float s = 0.0f;
    for (int i = 0; i < 6; ++i) {
        s += rand_uniform() - 0.5f;
    }
    return s * sqrtf(2.0f) * std_db;
}

static uint16_t input_dbm_to_adc_count(float in_dbm)
{
    float det_dbm = in_dbm + DSP_RF_PASSBAND_GAIN_DB;
    float volts = DSP_AD8318_V_AT_REF +
                  DSP_AD8318_SLOPE_V_PER_DB * (det_dbm - DSP_AD8318_REF_DBM);
    if (volts < 0.35f) { volts = 0.35f; }
    if (volts > 2.25f) { volts = 2.25f; }
    long counts = lroundf((volts / DSP_ADC_VREF_V) * DSP_ADC_MAX_COUNTS);
    if (counts < 0L) { counts = 0L; }
    if (counts > 4095L) { counts = 4095L; }
    return (uint16_t)counts;
}

static float dbm_to_mw(float dbm)
{
    return powf(10.0f, dbm / 10.0f);
}

static float mw_to_dbm(float mw)
{
    return 10.0f * log10f((mw > 1e-16f) ? mw : 1e-16f);
}

typedef struct {
    bool  tetra_enable;
    float tetra_peak_dbm;
    int   tetra_slots;      /* 1, 2, 3, or 4 */
    bool  cw_enable;
    float cw_dbm;
    bool  ign_enable;
    float ign_rate_hz;
    float ign_width_s;
    float ign_peak_dbm;
} synth_cfg_t;

static void generate_synth_adc(uint16_t *out, uint32_t n_samples, const synth_cfg_t *cfg)
{
    const float frame_s = 1.0f / DSP_TETRA_F1_HZ;
    const float slot_s = frame_s / 4.0f;
    const float ign_period_s = (cfg->ign_rate_hz > 0.0f) ? (1.0f / cfg->ign_rate_hz) : 1.0f;

    for (uint32_t i = 0U; i < n_samples; ++i) {
        float t = (float)i / DSP_SAMPLE_RATE_HZ;
        float nf_dbm = -103.2f + rand_noise_db(1.1f);
        float total_mw = dbm_to_mw(nf_dbm);

        if (cfg->cw_enable) {
            total_mw += dbm_to_mw(cfg->cw_dbm);
        }

        if (cfg->ign_enable) {
            float t_mod = fmodf(t, ign_period_s);
            if (t_mod < cfg->ign_width_s) {
                total_mw += dbm_to_mw(cfg->ign_peak_dbm);
            }
        }

        if (cfg->tetra_enable) {
            float t_frame = fmodf(t, frame_s);
            float active_end = (float)cfg->tetra_slots * slot_s;
            if (t_frame < active_end) {
                float t_slot = fmodf(t_frame, slot_s);
                float env = 1.0f;
                /* 0.6 ms guard + 0.5 ms ramp at slot boundaries */
                if (t_slot < 0.0005f || t_slot > (slot_s - 0.0005f)) {
                    env = 0.0f;
                } else if (t_slot < 0.0010f) {
                    float p = (t_slot - 0.0005f) / 0.0005f;
                    env = 0.5f * (1.0f - cosf((float)M_PI * p));
                } else if (t_slot > (slot_s - 0.0010f)) {
                    float p = (slot_s - 0.0005f - t_slot) / 0.0005f;
                    env = 0.5f * (1.0f - cosf((float)M_PI * p));
                }
                total_mw += dbm_to_mw(cfg->tetra_peak_dbm) * env;
            }
        }

        out[i] = input_dbm_to_adc_count(mw_to_dbm(total_mw));
    }
}

static uint8_t run_stream(const uint16_t *adc,
                          uint32_t n_samples,
                          sensitivity_mode_t mode,
                          alert_state_t *out_max_state,
                          uint8_t *out_max_score)
{
    tdma_dsp_ctx_t dsp;
    alert_sm_ctx_t sm;
    tdma_dsp_init(&dsp, mode);
    alert_sm_init(&sm, mode);

    uint8_t max_level = 0U;
    alert_state_t max_state = ALERT_STATE_IDLE;
    uint8_t max_score = 0U;

    for (uint32_t off = 0U; off + DSP_HOP_SAMPLES <= n_samples; off += DSP_HOP_SAMPLES) {
        tdma_dsp_result_t r = tdma_dsp_push_hop(&dsp, &adc[off], DSP_HOP_SAMPLES);
        alert_sm_update_dsp(&sm, &r);
        if (sm.alert_level > max_level) { max_level = sm.alert_level; }
        if (sm.state > max_state) { max_state = sm.state; }
        if (r.tdma_score > max_score) { max_score = r.tdma_score; }
    }

    if (out_max_state != NULL) { *out_max_state = max_state; }
    if (out_max_score != NULL) { *out_max_score = max_score; }
    return max_level;
}

static void test_adc_calibration_and_sram_budget(void)
{
    uint16_t c_low = input_dbm_to_adc_count(-95.0f);
    uint16_t c_mid = input_dbm_to_adc_count(-65.0f);
    uint16_t c_high = input_dbm_to_adc_count(-30.0f);

    /* Negative slope: higher RF power => lower ADC count */
    assert(c_low > c_mid);
    assert(c_mid > c_high);

    assert(fabsf(tdma_dsp_adc_to_dbm(c_low) - (-95.0f)) < 0.15f);
    assert(fabsf(tdma_dsp_adc_to_dbm(c_mid) - (-65.0f)) < 0.15f);
    assert(fabsf(tdma_dsp_adc_to_dbm(c_high) - (-30.0f)) < 0.15f);

    /* STM32G431CBT6 has 32 KB SRAM: DSP + SM static structs must fit comfortably < 16 KB */
    size_t ram_bytes = sizeof(tdma_dsp_ctx_t) + sizeof(alert_sm_ctx_t);
    assert(ram_bytes < 16384U);
    printf("  [PASS] test_adc_calibration_and_sram_budget (ctx RAM = %zu bytes)\n", ram_bytes);
}

static void test_noise_and_cw_and_ignition_rejection(void)
{
    enum { N = 24000 }; /* 1.2 s @ 20 kHz */
    static uint16_t adc[N];

    /* 1. Pure thermal noise */
    synth_cfg_t noise_cfg = {0};
    generate_synth_adc(adc, N, &noise_cfg);
    alert_state_t st = ALERT_STATE_HIGH;
    assert(run_stream(adc, N, SENS_MODE_HIGHWAY, &st, NULL) == 0U);
    assert(st == ALERT_STATE_IDLE);

    /* 2. Flat CW tower leakage (-55 dBm constant envelope) */
    synth_cfg_t cw_cfg = { .cw_enable = true, .cw_dbm = -55.0f };
    generate_synth_adc(adc, N, &cw_cfg);
    assert(run_stream(adc, N, SENS_MODE_HIGHWAY, &st, NULL) == 0U);
    assert(st == ALERT_STATE_IDLE);

    /* 3. Ignition impulse spikes at 17.65 Hz, 35.3 Hz, and 70.6 Hz */
    const float rates[3] = {17.647f, 35.294f, 70.588f};
    for (int k = 0; k < 3; ++k) {
        synth_cfg_t ign_cfg = {
            .ign_enable = true,
            .ign_rate_hz = rates[k],
            .ign_width_s = 0.0008f,
            .ign_peak_dbm = -30.0f
        };
        generate_synth_adc(adc, N, &ign_cfg);
        assert(run_stream(adc, N, SENS_MODE_HIGHWAY, &st, NULL) == 0U);
        assert(st == ALERT_STATE_IDLE);
    }

    printf("  [PASS] test_noise_and_cw_and_ignition_rejection\n");
}

static void test_tetra_detection_grading_and_coexistence(void)
{
    enum { N = 20000 }; /* 1.0 s @ 20 kHz */
    static uint16_t adc[N];

    /* Distant (-72 dBm) => LOW (1..3) */
    synth_cfg_t far_cfg = { .tetra_enable = true, .tetra_peak_dbm = -72.0f, .tetra_slots = 1 };
    generate_synth_adc(adc, N, &far_cfg);
    alert_state_t st = ALERT_STATE_IDLE;
    uint8_t score = 0U;
    uint8_t lvl_far = run_stream(adc, N, SENS_MODE_HIGHWAY, &st, &score);
    assert(lvl_far >= 1U && lvl_far <= 3U);
    assert(st == ALERT_STATE_LOW);
    assert(score >= 50U);

    /* Approaching (-55 dBm, 2-slot) => MEDIUM (4..6) */
    synth_cfg_t mid_cfg = { .tetra_enable = true, .tetra_peak_dbm = -55.0f, .tetra_slots = 2 };
    generate_synth_adc(adc, N, &mid_cfg);
    uint8_t lvl_mid = run_stream(adc, N, SENS_MODE_HIGHWAY, &st, &score);
    assert(lvl_mid >= 4U && lvl_mid <= 6U);
    assert(st == ALERT_STATE_MEDIUM);

    /* Immediate (-34 dBm, 4-slot) => HIGH (7..8) */
    synth_cfg_t close_cfg = { .tetra_enable = true, .tetra_peak_dbm = -34.0f, .tetra_slots = 4 };
    generate_synth_adc(adc, N, &close_cfg);
    uint8_t lvl_close = run_stream(adc, N, SENS_MODE_HIGHWAY, &st, &score);
    assert(lvl_close >= 7U && lvl_close <= 8U);
    assert(st == ALERT_STATE_HIGH);

    /* TETRA -58 dBm + simultaneous ignition spikes + CW base station */
    synth_cfg_t mix_cfg = {
        .tetra_enable = true, .tetra_peak_dbm = -58.0f, .tetra_slots = 1,
        .cw_enable = true, .cw_dbm = -75.0f,
        .ign_enable = true, .ign_rate_hz = 42.0f, .ign_width_s = 0.0005f, .ign_peak_dbm = -35.0f
    };
    generate_synth_adc(adc, N, &mix_cfg);
    uint8_t lvl_mix = run_stream(adc, N, SENS_MODE_HIGHWAY, &st, &score);
    assert(lvl_mix >= 3U && lvl_mix <= 6U);

    printf("  [PASS] test_tetra_detection_grading_and_coexistence\n");
}

static void test_alert_sm_hmi_button_and_telemetry(void)
{
    alert_sm_ctx_t sm;
    alert_sm_init(&sm, SENS_MODE_HIGHWAY);

    /* Idle HMI: D1 dim green, buzzer silent */
    alert_hmi_output_t hmi_idle = alert_sm_render_hmi(&sm, 25U);
    assert(hmi_idle.leds[0].g == 13U && hmi_idle.leds[0].r == 0U);
    assert(hmi_idle.leds[1].g == 0U);
    assert(!hmi_idle.buzzer_active);

    /* Drive attack to MEDIUM (-55 dBm) */
    tdma_dsp_result_t det = {
        .tick_index = 1U,
        .peak_dbm = -55.0f,
        .nf_dbm = -103.2f,
        .snr_db = 48.2f,
        .mod_rms_db = 12.0f,
        .spectral_ratio = 0.65f,
        .valid_burst_width = true,
        .tdma_score = 92U,
        .tdma_detected = true
    };
    for (uint8_t i = 0U; i < ALERT_ATTACK_TICKS; ++i) {
        alert_sm_update_dsp(&sm, &det);
    }
    assert(sm.state == ALERT_STATE_MEDIUM);
    assert(sm.alert_level == 5U);

    /* Check Orange-Red LEDs 0..4 and active buzzer */
    alert_hmi_output_t hmi_med = alert_sm_render_hmi(&sm, 10U);
    assert(hmi_med.leds[0].r == 255U && hmi_med.leds[0].g == 59U);
    assert(hmi_med.leds[4].r == 255U);
    assert(hmi_med.leds[5].r == 0U);
    assert(hmi_med.buzzer_active);

    /* Short button press (200 ms < 1000 ms) => Mutes active alert */
    bool mode_changed = false;
    alert_sm_poll_button(&sm, true, 1000U, &mode_changed);
    alert_sm_poll_button(&sm, false, 1200U, &mode_changed);
    assert(!mode_changed);
    assert(sm.muted);
    alert_hmi_output_t hmi_muted = alert_sm_render_hmi(&sm, 10U);
    assert(!hmi_muted.buzzer_active);

    /* Long button press (>= 1500 ms) => Cycles sensitivity HIGHWAY -> URBAN */
    alert_sm_poll_button(&sm, true, 2000U, &mode_changed);
    alert_sm_poll_button(&sm, true, 3600U, &mode_changed);
    assert(mode_changed);
    assert(sm.mode == SENS_MODE_URBAN);
    alert_sm_poll_button(&sm, false, 3700U, &mode_changed);

    /* Telemetry CSV format check */
    char telem[128];
    int n = alert_sm_format_telemetry(telem, sizeof(telem), 3700U, &det, &sm, 13800U);
    assert(n > 0);
    assert(strcmp(telem, "$ENV,3700,-550,-1032,92,5,URBAN,1,13800\r\n") == 0);

    /* Hold/decay back to IDLE after signal stops */
    tdma_dsp_result_t idle_res = { .tdma_detected = false, .peak_dbm = -103.0f, .nf_dbm = -103.0f };
    for (uint16_t i = 0U; i < ALERT_HOLD_TICKS; ++i) {
        alert_sm_update_dsp(&sm, &idle_res);
    }
    assert(sm.state == ALERT_STATE_IDLE);
    assert(sm.alert_level == 0U);
    assert(!sm.muted);

    printf("  [PASS] test_alert_sm_hmi_button_and_telemetry\n");
}

int main(void)
{
    printf("Running STM32G431 RF Alert Firmware Host Unit Tests...\n");
    test_adc_calibration_and_sram_budget();
    test_noise_and_cw_and_ignition_rejection();
    test_tetra_detection_grading_and_coexistence();
    test_alert_sm_hmi_button_and_telemetry();
    printf("ALL FIRMWARE TESTS PASSED!\n");
    return 0;
}
