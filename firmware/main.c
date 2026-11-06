/**
 * @file main.c
 * @brief STM32G431CBT6 main loop and peripheral hooks (passive RF envelope only).
 */

#include "alert_sm.h"
#include "hal_pins.h"
#include "tdma_dsp.h"

#include <stdbool.h>
#include <stdint.h>

/* HAL abstraction hooks */
#ifdef TARGET_STM32G431
#include "stm32g4xx.h"
#else
/* Host syntax-check / HIL stub definitions so main.c compiles cleanly with gcc */
typedef struct {
    volatile uint32_t CR3;
} host_pwr_stub_t;

static host_pwr_stub_t g_host_pwr_stub = {0U};
#define PWR (&g_host_pwr_stub)
#define PWR_CR3_UCPD1_DBDIS HAL_PWR_CR3_UCPD1_DBDIS
#define __WFI() ((void)0)
#endif

/* Static DMA and DSP buffers */
static volatile uint16_t g_adc_dma_buf[HAL_DMA_BUF_SAMPLES]; /* Ping-pong 1024 x 2B */
static volatile uint8_t  g_dma_half_ready = 0U;              /* Bit 0: half0, Bit 1: half1 */
static volatile uint32_t g_uptime_ms = 0U;

static tdma_dsp_ctx_t g_dsp_ctx;
static alert_sm_ctx_t g_alert_ctx;

/* Peripheral init and driver hooks */
static void hal_clock_and_power_init(void)
{
    /* UCPD1_DBDIS needed to kill PB6 dead-battery pulldown before I2C1 init */
    PWR->CR3 |= PWR_CR3_UCPD1_DBDIS;

    /* Target hardware sequence:
     * 1. Enable HSE (24.000 MHz crystal on PF0/PF1).
     * 2. Configure PLL: SYSCLK = 170.000 MHz, PLL48M1CLK = 48.000 MHz (USB FS).
     * 3. Configure Flash latency = 4 WS (Range 1 Boost Mode). */
}

static void hal_gpio_rf_frontend_init(void)
{
    /* Configure PB2 (RF_LNA_EN) = HIGH, PB10 (RF_DET_EN) = HIGH,
     * PB11 (STAT_LED_GRN) = heartbeat, PC13 (BTN_MUTE_SENS) = EXTI13 input.
     * Keep PA4 (CC1120_CS_N) = HIGH and PB1 (CC1120_RESET_N) = LOW/RX-only
     * so optional CC1120 never transmits. */
}

static void hal_tim2_adc1_dma_init(void)
{
    /* Configure TIM2 @ 170 MHz: PSC = HAL_TIM2_PSC (0), ARR = HAL_TIM2_ARR (8499)
     * -> Exact 20.000 kHz TRGO update event.
     * Configure ADC1_IN1 (PA0) triggered by TIM2_TRGO, 12-bit right-aligned,
     * streaming via DMA1_Ch1 circular mode into g_adc_dma_buf[1024] with
     * Half-Transfer (512) and Transfer-Complete (1024) interrupts enabled. */
    (void)g_adc_dma_buf;
}

static void hal_ws2812_dma_update(const alert_hmi_output_t *hmi)
{
    /* Convert 8x RGB -> 24-bit GRB PWM duty cycles (170 MHz / 800 kHz = 212 ticks)
     * and trigger TIM1_CH1 (PA8) + DMA1_Ch2 transfer to 8x SK6812-MINI LEDs. */
    (void)hmi;
}

static void hal_buzzer_pwm_set(bool active)
{
    /* Enable/disable TIM15_CH1 (PB14) 2.7 kHz 50% duty PWM to piezo MOSFET driver. */
    (void)active;
}

static void hal_oled_i2c_update(const tdma_dsp_result_t *dsp,
                                const alert_sm_ctx_t *sm,
                                uint16_t vin_mv)
{
    /* Write 128x64 SSD1306 framebuffer over 400 kHz I2C1 (PB6/PB7):
     * - Signal bar (0..8), Sensitivity mode (HIGHWAY/URBAN/LOW),
     *   Muted indicator, and automotive +12V rail sense (vin_mv). */
    (void)dsp;
    (void)sm;
    (void)vin_mv;
}

static void hal_usb_cdc_send_line(const char *line, int len)
{
    /* Queue read-only $ENV CSV telemetry onto USB FS CDC endpoint if enumerated. */
    (void)line;
    (void)len;
}

static bool hal_read_button_pc13(void)
{
    /* Read PC13 active-low tactile switch SW1 (returns true when pressed). */
    return false;
}

static uint16_t hal_read_vin_12v_mv(void)
{
    /* Read PA2 (ADC1_IN3) 11:1 divider -> millivolts (nominal ~13800 mV running). */
    return 13800U;
}

/* Interrupt hooks */

/** Called by DMA1_Channel1_IRQHandler on Half-Transfer (half=0) & Complete (half=1). */
void DMA1_Ch1_HalfComplete_Callback(uint8_t half_index)
{
    g_dma_half_ready |= (uint8_t)(1U << (half_index & 1U));
}

/** Called by SysTick_Handler every 1 ms. */
void SysTick_1ms_Callback(void)
{
    g_uptime_ms++;
}

/* Main loop */
static void process_dsp_half_buffer(const volatile uint16_t *src,
                                    uint32_t *last_ui_ms,
                                    bool *exit_loop_for_host)
{
    uint16_t local_hop[HAL_DMA_HALF_SAMPLES];
    for (uint16_t i = 0U; i < HAL_DMA_HALF_SAMPLES; ++i) {
        local_hop[i] = src[i];
    }

    tdma_dsp_result_t dsp_res = tdma_dsp_push_hop(&g_dsp_ctx, local_hop, HAL_DMA_HALF_SAMPLES);
    alert_sm_update_dsp(&g_alert_ctx, &dsp_res);

    bool mode_changed = false;
    alert_sm_poll_button(&g_alert_ctx, hal_read_button_pc13(), g_uptime_ms, &mode_changed);
    if (mode_changed) {
        tdma_dsp_set_mode(&g_dsp_ctx, g_alert_ctx.mode);
    }

    /* Update LED bar and buzzer cadence at 25.6 ms DSP tick rate */
    alert_hmi_output_t hmi = alert_sm_render_hmi(&g_alert_ctx, 26U);
    hal_ws2812_dma_update(&hmi);
    hal_buzzer_pwm_set(hmi.buzzer_active);

    /* 10 Hz OLED refresh & USB CDC read-only envelope telemetry */
    if ((g_uptime_ms - *last_ui_ms) >= 100U) {
        *last_ui_ms = g_uptime_ms;
        uint16_t vin_mv = hal_read_vin_12v_mv();
        hal_oled_i2c_update(&dsp_res, &g_alert_ctx, vin_mv);

        char telem[128];
        int n = alert_sm_format_telemetry(
            telem, sizeof(telem), g_uptime_ms, &dsp_res, &g_alert_ctx, vin_mv);
        if (n > 0) {
            hal_usb_cdc_send_line(telem, n);
        }
    }

    (void)exit_loop_for_host;
}

int main(void)
{
    hal_clock_and_power_init();
    hal_gpio_rf_frontend_init();

    tdma_dsp_init(&g_dsp_ctx, SENS_MODE_HIGHWAY);
    alert_sm_init(&g_alert_ctx, SENS_MODE_HIGHWAY);

    hal_tim2_adc1_dma_init();

    uint32_t last_ui_ms = 0U;
    bool running = true;

    while (running) {
        if (g_dma_half_ready & 0x01U) {
            g_dma_half_ready &= (uint8_t)~0x01U;
            process_dsp_half_buffer(&g_adc_dma_buf[0], &last_ui_ms, &running);
        } else if (g_dma_half_ready & 0x02U) {
            g_dma_half_ready &= (uint8_t)~0x02U;
            process_dsp_half_buffer(&g_adc_dma_buf[HAL_DMA_HALF_SAMPLES], &last_ui_ms, &running);
        } else {
#ifndef TARGET_STM32G431
            running = false; /* Exit immediately when smoke-run on host */
#else
            __WFI();
#endif
        }
    }

    return 0;
}
