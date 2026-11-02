/**
 * @file tdma_dsp.c
 * @brief 20.000 kHz Passive TETRA TDMA Envelope DSP Classifier (C11).
 */

#include "tdma_dsp.h"

#include <math.h>
#include <stddef.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

float tdma_dsp_mode_threshold_db(sensitivity_mode_t mode)
{
    switch (mode) {
    case SENS_MODE_URBAN:
        return 12.0f;
    case SENS_MODE_LOW:
        return 20.0f;
    case SENS_MODE_HIGHWAY:
    default:
        return 6.0f;
    }
}

float tdma_dsp_adc_to_dbm(uint16_t adc_count)
{
    float volts = ((float)adc_count / DSP_ADC_MAX_COUNTS) * DSP_ADC_VREF_V;
    float det_dbm = DSP_AD8318_REF_DBM +
                    (volts - DSP_AD8318_V_AT_REF) / DSP_AD8318_SLOPE_V_PER_DB;
    return det_dbm - DSP_RF_PASSBAND_GAIN_DB;
}

void tdma_dsp_init(tdma_dsp_ctx_t *ctx, sensitivity_mode_t mode)
{
    if (ctx == NULL) {
        return;
    }
    ctx->mode = (mode < SENS_MODE_COUNT) ? mode : SENS_MODE_HIGHWAY;
    ctx->ring_head = 0U;
    ctx->ring_fill = 0U;
    ctx->nf_dbm = -103.2f;
    ctx->nf_initialized = false;
    ctx->tick_count = 0U;
    for (uint16_t i = 0U; i < DSP_WINDOW_SAMPLES; ++i) {
        ctx->ring_adc[i] = 0U;
        ctx->work[i] = 0.0f;
    }
}

void tdma_dsp_set_mode(tdma_dsp_ctx_t *ctx, sensitivity_mode_t mode)
{
    if (ctx != NULL && mode < SENS_MODE_COUNT) {
        ctx->mode = mode;
    }
}

/* In-place O(N) sliding extremum over window W = DSP_DEGLITCH_WIN (power of 2).
 * find_max == false => sliding min (erode); find_max == true => sliding max (dilate). */
static void sliding_extremum_inplace(float *buf, uint16_t n, bool find_max)
{
    const uint16_t w = DSP_DEGLITCH_WIN;
    const uint16_t mask = (uint16_t)(w - 1U);
    float val_ring[DSP_DEGLITCH_WIN];
    uint16_t dq[DSP_DEGLITCH_WIN];
    uint16_t head = 0U;
    uint16_t tail = 0U;
    uint16_t count = 0U;

    for (uint16_t i = 0U; i < n; ++i) {
        float val = buf[i];

        if (count > 0U && i >= w && dq[head] <= (uint16_t)(i - w)) {
            head = (uint16_t)((head + 1U) & mask);
            count--;
        }

        val_ring[i & mask] = val;

        while (count > 0U) {
            uint16_t back_idx = dq[(uint16_t)((tail - 1U) & mask)];
            float back_val = val_ring[back_idx & mask];
            if (find_max ? (back_val <= val) : (back_val >= val)) {
                tail = (uint16_t)((tail - 1U) & mask);
                count--;
            } else {
                break;
            }
        }

        dq[tail] = i;
        tail = (uint16_t)((tail + 1U) & mask);
        count++;

        buf[i] = val_ring[dq[head] & mask];
    }
}

static bool is_valid_tetra_width(uint16_t run_len)
{
    return (run_len >= DSP_SLOT1_MIN_SAMPLES && run_len <= DSP_SLOT1_MAX_SAMPLES) ||
           (run_len >= DSP_SLOT2_MIN_SAMPLES && run_len <= DSP_SLOT2_MAX_SAMPLES) ||
           (run_len >= DSP_SLOT3_MIN_SAMPLES && run_len <= DSP_SLOT3_MAX_SAMPLES);
}

static void analyze_burst_widths(const float *deglitched,
                                 uint16_t n,
                                 float gate_dbm,
                                 bool *out_has_valid_slot,
                                 uint16_t *out_max_run)
{
    bool has_valid = false;
    uint16_t max_run = 0U;
    bool in_run = false;
    uint16_t run_start = 0U;

    for (uint16_t i = 0U; i < n; ++i) {
        bool above = (deglitched[i] >= gate_dbm);
        if (above && !in_run) {
            in_run = true;
            run_start = i;
        } else if (!above && in_run) {
            in_run = false;
            uint16_t run_len = (uint16_t)(i - run_start);
            if (run_len > max_run) {
                max_run = run_len;
            }
            if (run_start > 0U && is_valid_tetra_width(run_len)) {
                has_valid = true;
            }
        }
    }

    if (in_run) {
        uint16_t run_len = (uint16_t)(n - run_start);
        if (run_len > max_run) {
            max_run = run_len;
        }
        if (run_start > 0U && is_valid_tetra_width(run_len)) {
            has_valid = true;
        }
    }

    *out_has_valid_slot = has_valid;
    *out_max_run = max_run;
}

tdma_dsp_result_t tdma_dsp_push_hop(tdma_dsp_ctx_t *ctx,
                                    const uint16_t *adc_hop,
                                    uint16_t hop_len)
{
    tdma_dsp_result_t res;
    res.tick_index = 0U;
    res.peak_dbm = -103.2f;
    res.nf_dbm = -103.2f;
    res.snr_db = 0.0f;
    res.mod_rms_db = 0.0f;
    res.spectral_ratio = 0.0f;
    res.valid_burst_width = false;
    res.tdma_score = 0U;
    res.tdma_detected = false;

    if (ctx == NULL || adc_hop == NULL || hop_len == 0U) {
        return res;
    }

    ctx->tick_count++;
    res.tick_index = ctx->tick_count;

    float hop_min = 100.0f;
    for (uint16_t i = 0U; i < hop_len; ++i) {
        uint16_t sample = adc_hop[i];
        ctx->ring_adc[ctx->ring_head] = sample;
        ctx->ring_head = (uint16_t)((ctx->ring_head + 1U) & (DSP_WINDOW_SAMPLES - 1U));
        if (ctx->ring_fill < DSP_WINDOW_SAMPLES) {
            ctx->ring_fill++;
        }
        if (!ctx->nf_initialized) {
            float dbm = tdma_dsp_adc_to_dbm(sample);
            if (dbm < hop_min) {
                hop_min = dbm;
            }
        }
    }

    if (!ctx->nf_initialized) {
        ctx->nf_dbm = hop_min;
        ctx->nf_initialized = true;
    }

    if (ctx->ring_fill < DSP_WINDOW_SAMPLES) {
        res.peak_dbm = ctx->nf_dbm;
        res.nf_dbm = ctx->nf_dbm;
        return res;
    }

    /* Unroll circular ADC buffer into work[] as chronological dBm values */
    uint16_t idx = ctx->ring_head;
    for (uint16_t i = 0U; i < DSP_WINDOW_SAMPLES; ++i) {
        ctx->work[i] = tdma_dsp_adc_to_dbm(ctx->ring_adc[idx]);
        idx = (uint16_t)((idx + 1U) & (DSP_WINDOW_SAMPLES - 1U));
    }

    /* Morphological opening: erode (min) then dilate (max) over 3.2 ms */
    sliding_extremum_inplace(ctx->work, DSP_WINDOW_SAMPLES, false);
    sliding_extremum_inplace(ctx->work, DSP_WINDOW_SAMPLES, true);

    /* Extract peak & floor excluding initial filter edge transient */
    float peak_dbm = ctx->work[DSP_DEGLITCH_WIN];
    float win_floor_dbm = peak_dbm;
    for (uint16_t i = (uint16_t)(DSP_DEGLITCH_WIN + 1U); i < DSP_WINDOW_SAMPLES; ++i) {
        float v = ctx->work[i];
        if (v > peak_dbm) {
            peak_dbm = v;
        }
        if (v < win_floor_dbm) {
            win_floor_dbm = v;
        }
    }

    if (win_floor_dbm < ctx->nf_dbm) {
        ctx->nf_dbm += DSP_NF_ALPHA_DOWN * (win_floor_dbm - ctx->nf_dbm);
    } else {
        ctx->nf_dbm += DSP_NF_ALPHA_UP * (win_floor_dbm - ctx->nf_dbm);
    }

    float nf_dbm = ctx->nf_dbm;
    float snr_db = peak_dbm - nf_dbm;
    if (snr_db < 0.0f) {
        snr_db = 0.0f;
    }

    /* Compute excess above (nf_dbm - 2 dB) and its mean */
    float floor_ref = nf_dbm - 2.0f;
    float sum_excess = 0.0f;
    for (uint16_t i = 0U; i < DSP_WINDOW_SAMPLES; ++i) {
        float ex = ctx->work[i] - floor_ref;
        if (ex < 0.0f) {
            ex = 0.0f;
        }
        sum_excess += ex;
    }
    float mean_excess = sum_excess / (float)DSP_WINDOW_SAMPLES;

    /* Single-pass Hann-windowed Goertzel at 17.65 Hz, 35.29 Hz, 70.59 Hz */
    const double d_theta = (2.0 * M_PI) / (double)(DSP_WINDOW_SAMPLES - 1U);
    const double cos_d = cos(d_theta);
    double c_prev2 = 1.0;
    double c_prev1 = cos_d;

    const float c17 = 2.0f * cosf((float)((2.0 * M_PI * (double)DSP_TETRA_F1_HZ) / (double)DSP_SAMPLE_RATE_HZ));
    const float c35 = 2.0f * cosf((float)((2.0 * M_PI * (double)DSP_TETRA_F2_HZ) / (double)DSP_SAMPLE_RATE_HZ));
    const float c70 = 2.0f * cosf((float)((2.0 * M_PI * (double)DSP_TETRA_F4_HZ) / (double)DSP_SAMPLE_RATE_HZ));

    float q1_17 = 0.0f, q2_17 = 0.0f;
    float q1_35 = 0.0f, q2_35 = 0.0f;
    float q1_70 = 0.0f, q2_70 = 0.0f;
    float e_ac = 0.0f;
    float hann_sq_sum = 0.0f;

    for (uint16_t i = 0U; i < DSP_WINDOW_SAMPLES; ++i) {
        double cos_i;
        if (i == 0U) {
            cos_i = 1.0;
        } else if (i == 1U) {
            cos_i = cos_d;
        } else {
            cos_i = 2.0 * cos_d * c_prev1 - c_prev2;
            c_prev2 = c_prev1;
            c_prev1 = cos_i;
        }
        float w = 0.5f * (float)(1.0 - cos_i);
        float ex = ctx->work[i] - floor_ref;
        if (ex < 0.0f) {
            ex = 0.0f;
        }
        float y = (ex - mean_excess) * w;

        e_ac += y * y;
        hann_sq_sum += w * w;

        float q0_17 = c17 * q1_17 - q2_17 + y;
        q2_17 = q1_17;
        q1_17 = q0_17;

        float q0_35 = c35 * q1_35 - q2_35 + y;
        q2_35 = q1_35;
        q1_35 = q0_35;

        float q0_70 = c70 * q1_70 - q2_70 + y;
        q2_70 = q1_70;
        q1_70 = q0_70;
    }

    float p17 = q1_17 * q1_17 + q2_17 * q2_17 - c17 * q1_17 * q2_17;
    float p35 = q1_35 * q1_35 + q2_35 * q2_35 - c35 * q1_35 * q2_35;
    float p70 = q1_70 * q1_70 + q2_70 * q2_70 - c70 * q1_70 * q2_70;
    if (p17 < 0.0f) { p17 = 0.0f; }
    if (p35 < 0.0f) { p35 = 0.0f; }
    if (p70 < 0.0f) { p70 = 0.0f; }

    float e_tdma = (2.0f * (p17 + p35 + p70)) / (float)DSP_WINDOW_SAMPLES;
    float spectral_ratio = e_tdma / (e_ac + 1e-6f);
    float mod_rms_db = sqrtf(e_tdma / ((hann_sq_sum > 1e-6f) ? hann_sq_sum : 1e-6f));

    float thresh_db = tdma_dsp_mode_threshold_db(ctx->mode);
    float half_thresh = 0.5f * thresh_db;
    float gate_dbm = nf_dbm + ((half_thresh > 3.5f) ? half_thresh : 3.5f);

    bool has_valid_slot = false;
    uint16_t max_run = 0U;
    analyze_burst_widths(ctx->work, DSP_WINDOW_SAMPLES, gate_dbm, &has_valid_slot, &max_run);

    float p70_frac = ((2.0f * p70) / (float)DSP_WINDOW_SAMPLES) / (e_ac + 1e-6f);
    bool four_slot_valid = has_valid_slot && (p70_frac >= 0.05f) && (mod_rms_db >= 1.2f);
    bool is_flat_cw = (max_run >= DSP_CW_CONTINUOUS_MIN) && (mod_rms_db < 1.2f) && !four_slot_valid;
    bool valid_burst_width = (has_valid_slot || four_slot_valid) && !is_flat_cw;

    bool snr_ok = (snr_db >= thresh_db);
    bool mod_ok = (mod_rms_db >= 1.0f);
    bool spec_ok = (spectral_ratio >= 0.25f) || four_slot_valid;
    bool detected = snr_ok && mod_ok && spec_ok && valid_burst_width;

    uint8_t score = 0U;
    if (detected) {
        float eff_ratio = spectral_ratio;
        if (four_slot_valid && (p70_frac * 4.0f) > eff_ratio) {
            eff_ratio = p70_frac * 4.0f;
        }
        float ratio_norm = eff_ratio / 0.55f;
        if (ratio_norm > 1.0f) { ratio_norm = 1.0f; }
        float snr_norm = (snr_db - thresh_db + 3.0f) / 18.0f;
        if (snr_norm > 1.0f) { snr_norm = 1.0f; }
        if (snr_norm < 0.0f) { snr_norm = 0.0f; }
        float raw_score = ratio_norm * 55.0f + snr_norm * 45.0f;
        if (raw_score < 50.0f) { raw_score = 50.0f; }
        if (raw_score > 100.0f) { raw_score = 100.0f; }
        score = (uint8_t)lroundf(raw_score);
    } else if (snr_ok && mod_ok) {
        float raw_score = spectral_ratio * 40.0f;
        if (raw_score > 35.0f) { raw_score = 35.0f; }
        score = (uint8_t)lroundf(raw_score);
    }

    res.peak_dbm = peak_dbm;
    res.nf_dbm = nf_dbm;
    res.snr_db = snr_db;
    res.mod_rms_db = mod_rms_db;
    res.spectral_ratio = spectral_ratio;
    res.valid_burst_width = valid_burst_width;
    res.tdma_score = score;
    res.tdma_detected = detected;
    return res;
}
