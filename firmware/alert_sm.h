/**
 * @file alert_sm.h
 * @brief Proximity alert state machine, button handler, LED bar, and buzzer drivers.
 */

#ifndef ALERT_SM_H
#define ALERT_SM_H

#include "tdma_dsp.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ALERT_LED_COUNT         8U
#define ALERT_ATTACK_TICKS      3U      /* 3 * 25.6 ms = 76.8 ms after window fill */
#define ALERT_HOLD_TICKS        98U     /* 98 * 25.6 ms = 2.51 s hold/decay */

typedef enum {
    ALERT_STATE_IDLE   = 0,
    ALERT_STATE_LOW    = 1, /* AlertLevel 1..3: Distant (Amber) */
    ALERT_STATE_MEDIUM = 2, /* AlertLevel 4..6: Approaching (Orange-Red) */
    ALERT_STATE_HIGH   = 3  /* AlertLevel 7..8: Immediate (Pulsing Red) */
} alert_state_t;

typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
} alert_rgb_t;

typedef struct {
    alert_rgb_t leds[ALERT_LED_COUNT];
    bool        buzzer_active;  /* True when TIM15_CH1 2.7 kHz PWM should be enabled */
} alert_hmi_output_t;

typedef struct {
    sensitivity_mode_t mode;
    uint8_t  attack_ticks;
    uint8_t  hold_ticks;
    uint8_t  consec_hits;
    uint16_t hold_counter;
    uint8_t  alert_level;       /* 0..8 */
    alert_state_t state;
    float    held_peak_dbm;
    bool     muted;
    bool     chirp_pending;     /* One-shot 60 ms chirp on IDLE -> LOW entry */

    /* Button debounce & short/long press tracking (SW1 active-low on PC13) */
    bool     btn_prev_pressed;
    uint32_t btn_press_start_ms;
    bool     btn_long_handled;

    /* Periodic HMI cadence timers (ms) */
    uint32_t hmi_cycle_ms;
} alert_sm_ctx_t;

/** Initialize alert state machine with default sensitivity mode. */
void alert_sm_init(alert_sm_ctx_t *ctx, sensitivity_mode_t mode);

/** Map Peak dBm to bar level 1..8 (ARCHITECTURE.md §4.3). */
uint8_t alert_sm_map_peak_to_level(float peak_dbm);

/** Map bar level 0..8 to IDLE/LOW/MEDIUM/HIGH state. */
alert_state_t alert_sm_level_to_state(uint8_t level);

/** Update proximity alert state machine with latest DSP tick result. */
void alert_sm_update_dsp(alert_sm_ctx_t *ctx, const tdma_dsp_result_t *dsp);

/** Toggle mute when alert is active. */
void alert_sm_toggle_mute(alert_sm_ctx_t *ctx);

/** Cycle sensitivity mode: HIGHWAY -> URBAN -> LOW -> HIGHWAY. */
sensitivity_mode_t alert_sm_cycle_sensitivity(alert_sm_ctx_t *ctx);

/**
 * @brief Process debounced SW1 button state at periodic tick (e.g. every 10-25 ms).
 * @param pressed    true if PC13 is currently low (pressed)
 * @param now_ms     monotonic millisecond timestamp
 * @param out_mode_changed optional output flag set true when sensitivity cycles
 */
void alert_sm_poll_button(alert_sm_ctx_t *ctx,
                          bool pressed,
                          uint32_t now_ms,
                          bool *out_mode_changed);

/**
 * @brief Generate 8x SK6812-MINI RGB bar values and 2.7 kHz buzzer gate state.
 * @param dt_ms elapsed milliseconds since last HMI tick (e.g. 25 ms)
 */
alert_hmi_output_t alert_sm_render_hmi(alert_sm_ctx_t *ctx, uint32_t dt_ms);

/**
 * @brief Format USB CDC read-only envelope telemetry CSV line:
 *        "$ENV,<uptime_ms>,<peak_dbm_x10>,<nf_dbm_x10>,<tdma_score_0_100>,<alert_0_8>,<mode>,<muted>,<vin_mv>\r\n"
 */
int alert_sm_format_telemetry(char *buf,
                              size_t buf_len,
                              uint32_t uptime_ms,
                              const tdma_dsp_result_t *dsp,
                              const alert_sm_ctx_t *sm,
                              uint16_t vin_mv);

#ifdef __cplusplus
}
#endif

#endif /* ALERT_SM_H */
