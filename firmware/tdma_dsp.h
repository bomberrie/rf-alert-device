/**
 * @file tdma_dsp.h
 * @brief 20.000 kHz passive TETRA TDMA envelope DSP classifier (C11).
 *
 * Matches sim/dsp_classifier.py; ~12.4 KB static SRAM on STM32G431CBT6.
 */

#ifndef TDMA_DSP_H
#define TDMA_DSP_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* DSP timing and window constants */
#define DSP_SAMPLE_RATE_HZ          20000.0f
#define DSP_HOP_SAMPLES             512U        /* 25.6 ms per DMA half-buffer */
#define DSP_WINDOW_SAMPLES          2048U       /* 102.4 ms sliding analysis window */
#define DSP_DEGLITCH_WIN            64U         /* 3.2 ms morphological opening (power of 2) */

#define DSP_TETRA_F1_HZ             17.6470588f /* 1 / 56.67 ms TETRA frame rate */
#define DSP_TETRA_F2_HZ             35.2941176f /* 2x frame harmonic */
#define DSP_TETRA_F4_HZ             70.5882353f /* 4x slot rate (14.17 ms) */

/* Slot acceptance widths in samples @ 20.000 kHz */
#define DSP_SLOT1_MIN_SAMPLES       230U        /* 11.5 ms */
#define DSP_SLOT1_MAX_SAMPLES       340U        /* 17.0 ms */
#define DSP_SLOT2_MIN_SAMPLES       480U        /* 24.0 ms */
#define DSP_SLOT2_MAX_SAMPLES       660U        /* 33.0 ms */
#define DSP_SLOT3_MIN_SAMPLES       740U        /* 37.0 ms */
#define DSP_SLOT3_MAX_SAMPLES       920U        /* 46.0 ms */
#define DSP_CW_CONTINUOUS_MIN       1040U       /* > 52.0 ms flat plateau */

/* AD8318 and front-end calibration defaults */
#define DSP_ADC_VREF_V              3.000f
#define DSP_ADC_MAX_COUNTS          4095.0f
#define DSP_AD8318_REF_DBM          (-65.0f)
#define DSP_AD8318_V_AT_REF         2.100f
#define DSP_AD8318_SLOPE_V_PER_DB   (-0.0245f)
#define DSP_RF_PASSBAND_GAIN_DB     31.7f

/* Asymmetric noise-floor tracker rates (per 25.6 ms DSP tick) */
#define DSP_NF_ALPHA_DOWN           0.30f
#define DSP_NF_ALPHA_UP             0.025f

/* Sensitivity modes */
typedef enum {
    SENS_MODE_HIGHWAY = 0,  /* +6 dB above NF_est */
    SENS_MODE_URBAN   = 1,  /* +12 dB above NF_est */
    SENS_MODE_LOW     = 2,  /* +20 dB above NF_est */
    SENS_MODE_COUNT   = 3
} sensitivity_mode_t;

/* DSP output and context structs */
typedef struct {
    uint32_t tick_index;
    float    peak_dbm;
    float    nf_dbm;
    float    snr_db;
    float    mod_rms_db;
    float    spectral_ratio;
    bool     valid_burst_width;
    uint8_t  tdma_score;        /* 0..100 */
    bool     tdma_detected;
} tdma_dsp_result_t;

typedef struct {
    sensitivity_mode_t mode;
    uint16_t ring_adc[DSP_WINDOW_SAMPLES];      /* 4,096 B circular ADC buffer */
    float    work[DSP_WINDOW_SAMPLES];          /* 8,192 B in-place DSP scratch buffer */
    uint16_t ring_head;
    uint16_t ring_fill;
    float    nf_dbm;
    bool     nf_initialized;
    uint32_t tick_count;
} tdma_dsp_ctx_t;

/* Public API */

/** Initialize DSP context with default noise floor and sensitivity mode. */
void tdma_dsp_init(tdma_dsp_ctx_t *ctx, sensitivity_mode_t mode);

/** Update active sensitivity mode (HIGHWAY / URBAN / LOW). */
void tdma_dsp_set_mode(tdma_dsp_ctx_t *ctx, sensitivity_mode_t mode);

/** Return detection SNR threshold (dB) for the given sensitivity mode. */
float tdma_dsp_mode_threshold_db(sensitivity_mode_t mode);

/** Convert raw 12-bit PA0 ADC count to input-referred dBm at SMA. */
float tdma_dsp_adc_to_dbm(uint16_t adc_count);

/**
 * @brief Push one hop of 12-bit ADC samples (typically 512 samples = 25.6 ms)
 *        and execute the full TDMA envelope classification pipeline.
 */
tdma_dsp_result_t tdma_dsp_push_hop(tdma_dsp_ctx_t *ctx,
                                    const uint16_t *adc_hop,
                                    uint16_t hop_len);

#ifdef __cplusplus
}
#endif

#endif /* TDMA_DSP_H */
