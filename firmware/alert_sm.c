/**
 * @file alert_sm.c
 * @brief Proximity Alert State Machine, Button Handler, LED Bar & Buzzer Drivers.
 */

#include "alert_sm.h"
#include "hal_pins.h"

#include <math.h>
#include <stdio.h>

void alert_sm_init(alert_sm_ctx_t *ctx, sensitivity_mode_t mode)
{
    if (ctx == NULL) {
        return;
    }
    ctx->mode = (mode < SENS_MODE_COUNT) ? mode : SENS_MODE_HIGHWAY;
    ctx->attack_ticks = ALERT_ATTACK_TICKS;
    ctx->hold_ticks = ALERT_HOLD_TICKS;
    ctx->consec_hits = 0U;
    ctx->hold_counter = 0U;
    ctx->alert_level = 0U;
    ctx->state = ALERT_STATE_IDLE;
    ctx->held_peak_dbm = -120.0f;
    ctx->muted = false;
    ctx->chirp_pending = false;
    ctx->btn_prev_pressed = false;
    ctx->btn_press_start_ms = 0U;
    ctx->btn_long_handled = false;
    ctx->hmi_cycle_ms = 0U;
}

uint8_t alert_sm_map_peak_to_level(float peak_dbm)
{
    if (peak_dbm < -70.0f) { return 1U; }
    if (peak_dbm < -66.0f) { return 2U; }
    if (peak_dbm < -62.0f) { return 3U; }
    if (peak_dbm < -57.0f) { return 4U; }
    if (peak_dbm < -52.0f) { return 5U; }
    if (peak_dbm < -46.0f) { return 6U; }
    if (peak_dbm < -38.0f) { return 7U; }
    return 8U;
}

alert_state_t alert_sm_level_to_state(uint8_t level)
{
    if (level == 0U) { return ALERT_STATE_IDLE; }
    if (level <= 3U) { return ALERT_STATE_LOW; }
    if (level <= 6U) { return ALERT_STATE_MEDIUM; }
    return ALERT_STATE_HIGH;
}

void alert_sm_update_dsp(alert_sm_ctx_t *ctx, const tdma_dsp_result_t *dsp)
{
    if (ctx == NULL || dsp == NULL) {
        return;
    }

    uint8_t prev_level = ctx->alert_level;

    if (dsp->tdma_detected) {
        if (ctx->consec_hits < 255U) {
            ctx->consec_hits++;
        }
        if (ctx->alert_level > 0U || ctx->consec_hits >= ctx->attack_ticks) {
            uint8_t new_level = alert_sm_map_peak_to_level(dsp->peak_dbm);
            if (new_level >= ctx->alert_level) {
                ctx->alert_level = new_level;
                ctx->held_peak_dbm = dsp->peak_dbm;
            } else if (dsp->peak_dbm < (ctx->held_peak_dbm - 2.0f)) {
                uint8_t stepped = (ctx->alert_level > 1U) ? (uint8_t)(ctx->alert_level - 1U) : 1U;
                ctx->alert_level = (new_level > stepped) ? new_level : stepped;
                ctx->held_peak_dbm = dsp->peak_dbm;
            }
            ctx->hold_counter = ctx->hold_ticks;
        }
    } else {
        ctx->consec_hits = 0U;
        if (ctx->hold_counter > 0U) {
            ctx->hold_counter--;
            if (ctx->hold_counter == 0U) {
                ctx->alert_level = 0U;
                ctx->held_peak_dbm = -120.0f;
                ctx->muted = false;
                ctx->chirp_pending = false;
            } else if (ctx->hold_counter < (ctx->hold_ticks / 4U) &&
                       (ctx->hold_counter % 8U) == 0U) {
                if (ctx->alert_level > 1U) {
                    ctx->alert_level--;
                }
            }
        }
    }

    ctx->state = alert_sm_level_to_state(ctx->alert_level);

    /* Trigger single 60 ms chirp on fresh entry into LOW (Distant) from IDLE */
    if (prev_level == 0U && ctx->alert_level > 0U) {
        ctx->hmi_cycle_ms = 0U;
        if (ctx->state == ALERT_STATE_LOW) {
            ctx->chirp_pending = true;
        }
    }
}

void alert_sm_toggle_mute(alert_sm_ctx_t *ctx)
{
    if (ctx != NULL && ctx->alert_level > 0U) {
        ctx->muted = !ctx->muted;
    }
}

sensitivity_mode_t alert_sm_cycle_sensitivity(alert_sm_ctx_t *ctx)
{
    if (ctx == NULL) {
        return SENS_MODE_HIGHWAY;
    }
    ctx->mode = (sensitivity_mode_t)(((int)ctx->mode + 1) % (int)SENS_MODE_COUNT);
    return ctx->mode;
}

void alert_sm_poll_button(alert_sm_ctx_t *ctx,
                          bool pressed,
                          uint32_t now_ms,
                          bool *out_mode_changed)
{
    if (out_mode_changed != NULL) {
        *out_mode_changed = false;
    }
    if (ctx == NULL) {
        return;
    }

    if (pressed && !ctx->btn_prev_pressed) {
        ctx->btn_press_start_ms = now_ms;
        ctx->btn_long_handled = false;
    } else if (pressed && ctx->btn_prev_pressed) {
        uint32_t held_ms = now_ms - ctx->btn_press_start_ms;
        if (!ctx->btn_long_handled && held_ms >= HAL_BTN_LONG_MIN_MS) {
            alert_sm_cycle_sensitivity(ctx);
            ctx->btn_long_handled = true;
            if (out_mode_changed != NULL) {
                *out_mode_changed = true;
            }
        }
    } else if (!pressed && ctx->btn_prev_pressed) {
        uint32_t held_ms = now_ms - ctx->btn_press_start_ms;
        if (!ctx->btn_long_handled &&
            held_ms >= HAL_BTN_DEBOUNCE_MS &&
            held_ms < HAL_BTN_SHORT_MAX_MS) {
            alert_sm_toggle_mute(ctx);
        }
    }

    ctx->btn_prev_pressed = pressed;
}

alert_hmi_output_t alert_sm_render_hmi(alert_sm_ctx_t *ctx, uint32_t dt_ms)
{
    alert_hmi_output_t out;
    for (uint8_t i = 0U; i < ALERT_LED_COUNT; ++i) {
        out.leds[i].r = 0U;
        out.leds[i].g = 0U;
        out.leds[i].b = 0U;
    }
    out.buzzer_active = false;

    if (ctx == NULL) {
        return out;
    }

    ctx->hmi_cycle_ms += dt_ms;

    /* LED bar rendering */
    switch (ctx->state) {
    case ALERT_STATE_IDLE:
        /* D1 @ ~5% Dim Green heartbeat */
        out.leds[0].r = 0U;
        out.leds[0].g = 13U;
        out.leds[0].b = 0U;
        break;

    case ALERT_STATE_LOW:
        /* 1..3 LEDs Amber (#FFA000) */
        for (uint8_t i = 0U; i < ctx->alert_level && i < ALERT_LED_COUNT; ++i) {
            out.leds[i].r = 255U;
            out.leds[i].g = 160U;
            out.leds[i].b = 0U;
        }
        break;

    case ALERT_STATE_MEDIUM:
        /* 4..6 LEDs Orange-Red (#FF3B00) */
        for (uint8_t i = 0U; i < ctx->alert_level && i < ALERT_LED_COUNT; ++i) {
            out.leds[i].r = 255U;
            out.leds[i].g = 59U;
            out.leds[i].b = 0U;
        }
        break;

    case ALERT_STATE_HIGH: {
        /* 7..8 LEDs pulsing Red (#FF0000) @ ~4 Hz pulse */
        bool pulse_bright = ((ctx->hmi_cycle_ms % 250U) < 150U);
        uint8_t red_val = pulse_bright ? 255U : 64U;
        for (uint8_t i = 0U; i < ctx->alert_level && i < ALERT_LED_COUNT; ++i) {
            out.leds[i].r = red_val;
            out.leds[i].g = 0U;
            out.leds[i].b = 0U;
        }
        break;
    }
    }

    /* Buzzer Cadence Generation (2.7 kHz TIM15_CH1) */
    if (!ctx->muted) {
        if (ctx->state == ALERT_STATE_LOW) {
            if (ctx->chirp_pending) {
                if (ctx->hmi_cycle_ms < 60U) {
                    out.buzzer_active = true;
                } else {
                    ctx->chirp_pending = false;
                }
            }
        } else if (ctx->state == ALERT_STATE_MEDIUM) {
            /* Double beep every 1500 ms: [0..75), [150..225) */
            uint32_t phase = ctx->hmi_cycle_ms % 1500U;
            if (phase < 75U || (phase >= 150U && phase < 225U)) {
                out.buzzer_active = true;
            }
        } else if (ctx->state == ALERT_STATE_HIGH) {
            /* Rapid triple beep every 700 ms: [0..60), [110..170), [220..280) */
            uint32_t phase = ctx->hmi_cycle_ms % 700U;
            if (phase < 60U ||
                (phase >= 110U && phase < 170U) ||
                (phase >= 220U && phase < 280U)) {
                out.buzzer_active = true;
            }
        }
    }

    return out;
}

static const char *mode_name_str(sensitivity_mode_t mode)
{
    switch (mode) {
    case SENS_MODE_URBAN:   return "URBAN";
    case SENS_MODE_LOW:     return "LOW";
    case SENS_MODE_HIGHWAY:
    default:                return "HIGHWAY";
    }
}

int alert_sm_format_telemetry(char *buf,
                              size_t buf_len,
                              uint32_t uptime_ms,
                              const tdma_dsp_result_t *dsp,
                              const alert_sm_ctx_t *sm,
                              uint16_t vin_mv)
{
    if (buf == NULL || buf_len == 0U || dsp == NULL || sm == NULL) {
        return -1;
    }
    long peak_x10 = lroundf(dsp->peak_dbm * 10.0f);
    long nf_x10 = lroundf(dsp->nf_dbm * 10.0f);

    return snprintf(buf,
                    buf_len,
                    "$ENV,%lu,%ld,%ld,%u,%u,%s,%u,%u\r\n",
                    (unsigned long)uptime_ms,
                    peak_x10,
                    nf_x10,
                    (unsigned int)dsp->tdma_score,
                    (unsigned int)sm->alert_level,
                    mode_name_str(sm->mode),
                    sm->muted ? 1U : 0U,
                    (unsigned int)vin_mv);
}
