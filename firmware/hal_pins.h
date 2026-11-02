/**
 * @file hal_pins.h
 * @brief STM32G431CBT6 pinout, clock, and peripheral definitions.
 */

#ifndef HAL_PINS_H
#define HAL_PINS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* System clock and ADC sampling */
#define HAL_HSE_HZ              24000000UL  /* 24.000 MHz crystal on PF0/PF1 */
#define HAL_SYSCLK_HZ           170000000UL /* PLL -> 170.000 MHz SYSCLK */
#define HAL_USB_CLK_HZ          48000000UL  /* Exact 48.000 MHz USB FS clock */

#define HAL_ADC_SAMPLE_RATE_HZ  20000UL     /* 50.0 us sampling period */
#define HAL_TIM2_PSC            0U
#define HAL_TIM2_ARR            8499U       /* 170 MHz / (8499 + 1) = 20,000 Hz */

#define HAL_DMA_HALF_SAMPLES    512U        /* 25.6 ms per ping-pong half-buffer */
#define HAL_DMA_BUF_SAMPLES     1024U       /* Ping + Pong total ADC DMA buffer */

#define HAL_ADC_VREF_MV         3000U       /* +3.000 V precision VREF+ (REF3030) */
#define HAL_ADC_MAX_COUNTS      4095U       /* 12-bit ADC1/ADC2 resolution */

#define HAL_BUZZER_PWM_HZ       2700U       /* TIM15_CH1 nominal piezo frequency */
#define HAL_OLED_I2C_HZ         400000UL    /* 400 kHz I2C1 Fast-Mode */
#define HAL_OLED_I2C_ADDR       0x3CU       /* 0.96" SSD1306 7-bit I2C address */
#define HAL_LED_COUNT           8U          /* D1..D8 SK6812-MINI RGB bar */

/* STM32G431CBT6 GPIO port and pin map */
typedef enum {
    HAL_PORT_A = 0,
    HAL_PORT_B = 1,
    HAL_PORT_C = 2,
    HAL_PORT_F = 5
} hal_port_t;

/* Analog Inputs */
#define PIN_RF_ENV_LOG_PORT     HAL_PORT_A
#define PIN_RF_ENV_LOG_PIN      0U          /* PA0: ADC1_IN1 (AD8318 VOUT, TIM2_TRGO->DMA1_Ch1) */

#define PIN_RF_ENV_TEMP_PORT    HAL_PORT_A
#define PIN_RF_ENV_TEMP_PIN     1U          /* PA1: ADC2_IN2 (AD8318 VTEMP @ 10 Hz) */

#define PIN_VIN_12V_SENSE_PORT  HAL_PORT_A
#define PIN_VIN_12V_SENSE_PIN   2U          /* PA2: ADC1_IN3 (11:1 automotive 12V divider) */

#define PIN_VREF_DIAG_PORT      HAL_PORT_A
#define PIN_VREF_DIAG_PIN       3U          /* PA3: ADC2_IN3 (mid-rail diagnostic) */

/* Optional CC1120 RX-Only Narrowband RSSI Helper (SPI1, PA4..PA7, PB0..PB1) */
#define PIN_CC1120_CS_N_PORT    HAL_PORT_A
#define PIN_CC1120_CS_N_PIN     4U          /* PA4: Soft NSS, active-low */

#define PIN_CC1120_SCK_PORT     HAL_PORT_A
#define PIN_CC1120_SCK_PIN      5U          /* PA5: SPI1_SCK (AF5, <= 8 MHz) */

#define PIN_CC1120_MISO_PORT    HAL_PORT_A
#define PIN_CC1120_MISO_PIN     6U          /* PA6: SPI1_MISO (AF5) */

#define PIN_CC1120_MOSI_PORT    HAL_PORT_A
#define PIN_CC1120_MOSI_PIN     7U          /* PA7: SPI1_MOSI (AF5) */

#define PIN_CC1120_GPIO0_PORT   HAL_PORT_B
#define PIN_CC1120_GPIO0_PIN    0U          /* PB0: EXTI0 RSSI-valid strobe */

#define PIN_CC1120_RESET_N_PORT HAL_PORT_B
#define PIN_CC1120_RESET_N_PIN  1U          /* PB1: Active-low hardware reset */

/* RF Front-End Power & Diagnostics */
#define PIN_RF_LNA_EN_PORT      HAL_PORT_B
#define PIN_RF_LNA_EN_PIN       2U          /* PB2: Active-high LNA1+LNA2 bias enable */

#define PIN_RF_DET_EN_PORT      HAL_PORT_B
#define PIN_RF_DET_EN_PIN       10U         /* PB10: Active-high AD8318 ENBL */

#define PIN_STAT_LED_GRN_PORT   HAL_PORT_B
#define PIN_STAT_LED_GRN_PIN    11U         /* PB11: On-board green heartbeat LED */

/* HMI Outputs & Inputs */
#define PIN_LED_BAR_DIN_PORT    HAL_PORT_A
#define PIN_LED_BAR_DIN_PIN     8U          /* PA8: TIM1_CH1 (AF6) + DMA1_Ch2 (800 kHz NZR) */

#define PIN_BUZZER_PWM_PORT     HAL_PORT_B
#define PIN_BUZZER_PWM_PIN      14U         /* PB14: TIM15_CH1 (AF2, 2.7 kHz PWM) */

#define PIN_OLED_SCL_PORT       HAL_PORT_B
#define PIN_OLED_SCL_PIN        6U          /* PB6: I2C1_SCL (AF4) - requires PWR_CR3_UCPD1_DBDIS! */

#define PIN_OLED_SDA_PORT       HAL_PORT_B
#define PIN_OLED_SDA_PIN        7U          /* PB7: I2C1_SDA (AF4) */

#define PIN_OLED_RES_N_PORT     HAL_PORT_B
#define PIN_OLED_RES_N_PIN      5U          /* PB5: Optional OLED reset */

#define PIN_BTN_MUTE_SENS_PORT  HAL_PORT_C
#define PIN_BTN_MUTE_SENS_PIN   13U         /* PC13: EXTI13 active-low tactile switch SW1 */

/* Debug UART & USB FS */
#define PIN_DBG_UART_TX_PORT    HAL_PORT_A
#define PIN_DBG_UART_TX_PIN     9U          /* PA9: USART1_TX (AF7) */

#define PIN_DBG_UART_RX_PORT    HAL_PORT_A
#define PIN_DBG_UART_RX_PIN     10U         /* PA10: USART1_RX (AF7) */

#define PIN_USB_DM_PORT         HAL_PORT_A
#define PIN_USB_DM_PIN          11U         /* PA11: USB_DM */

#define PIN_USB_DP_PORT         HAL_PORT_A
#define PIN_USB_DP_PIN          12U         /* PA12: USB_DP */

/* STM32G431 enables UCPD1 dead-battery pull-down on PB6 (OLED_SCL) after reset
 * unless PWR_CR3_UCPD1_DBDIS (bit 14 of PWR->CR3) is explicitly set at boot. */
#define HAL_PWR_CR3_UCPD1_DBDIS (1UL << 14)

/* Button debounce and hold thresholds */
#define HAL_BTN_DEBOUNCE_MS     30U
#define HAL_BTN_SHORT_MAX_MS    1000U       /* < 1.0 s => Mute / Ack */
#define HAL_BTN_LONG_MIN_MS     1500U       /* >= 1.5 s => Cycle Sensitivity */

#ifdef __cplusplus
}
#endif

#endif /* HAL_PINS_H */
