#include "drive_8871.h"
#include "stm32f1xx_hal.h"

#define DRIVE_8871_PWM_FREQUENCY_HZ 20000U
#define DRIVE_8871_GPIO_PORT GPIOB
#define DRIVE_8871_IN1_PIN GPIO_PIN_0
#define DRIVE_8871_IN2_PIN GPIO_PIN_1

static TIM_HandleTypeDef htim3;
static bool initialized;
static int16_t applied_duty;   /* permille, -1000..1000 */

static void set_pwm_for_duty(int16_t duty_permille)
{
    uint32_t duty_magnitude = (duty_permille < 0)
        ? (uint32_t)(-(int32_t)duty_permille)
        : (uint32_t)duty_permille;
    uint32_t pulse = ((htim3.Init.Period + 1U) * duty_magnitude) / 1000U;

    if (duty_permille > 0) {
        __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_4, 0U);
        __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, pulse);
    } else if (duty_permille < 0) {
        __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, 0U);
        __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_4, pulse);
    } else {
        __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, 0U);
        __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_4, 0U);
    }
}

bool drive_8871_init(void)
{
    initialized = false;

    uint32_t timer_clock_hz = HAL_RCC_GetPCLK1Freq();
    if ((RCC->CFGR & RCC_CFGR_PPRE1) >= RCC_CFGR_PPRE1_DIV2) {
        timer_clock_hz *= 2U;
    }

    uint32_t timer_period = timer_clock_hz / DRIVE_8871_PWM_FREQUENCY_HZ;
    if (timer_period == 0U || timer_period > 0x10000U) {
        return false;
    }

    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_TIM3_CLK_ENABLE();

    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = DRIVE_8871_IN1_PIN | DRIVE_8871_IN2_PIN;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(DRIVE_8871_GPIO_PORT, &gpio);

    htim3.Instance = TIM3;
    htim3.Init.Prescaler = 0U;
    htim3.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim3.Init.Period = timer_period - 1U;
    htim3.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim3.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    if (HAL_TIM_PWM_Init(&htim3) != HAL_OK) {
        return false;
    }

    TIM_OC_InitTypeDef output_compare = {0};
    output_compare.OCMode = TIM_OCMODE_PWM1;
    output_compare.Pulse = 0U;
    output_compare.OCPolarity = TIM_OCPOLARITY_HIGH;
    output_compare.OCFastMode = TIM_OCFAST_DISABLE;
    if (HAL_TIM_PWM_ConfigChannel(&htim3, &output_compare, TIM_CHANNEL_3) != HAL_OK ||
        HAL_TIM_PWM_ConfigChannel(&htim3, &output_compare, TIM_CHANNEL_4) != HAL_OK) {
        return false;
    }

    if (HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_3) != HAL_OK ||
        HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_4) != HAL_OK) {
        return false;
    }

    applied_duty = 0;
    initialized = true;
    return true;
}

bool drive_8871_set_duty(int16_t duty_permille)
{
    if (!initialized || duty_permille < -1000 || duty_permille > 1000) {
        return false;
    }

    if ((applied_duty > 0 && duty_permille < 0) ||
        (applied_duty < 0 && duty_permille > 0)) {
        /* Reversing: ramp down to 0 first, 1 % per millisecond. */
        while (applied_duty != 0) {
            if (applied_duty > 0) {
                applied_duty = (applied_duty > 10) ? (int16_t)(applied_duty - 10) : 0;
            } else {
                applied_duty = (applied_duty < -10) ? (int16_t)(applied_duty + 10) : 0;
            }
            set_pwm_for_duty(applied_duty);
            HAL_Delay(1U);
        }

        HAL_Delay(1U);
    }

    set_pwm_for_duty(duty_permille);
    applied_duty = duty_permille;

    return true;
}

bool drive_8871_set_speed(int8_t speed_percent)
{
    if (speed_percent < -100 || speed_percent > 100) {
        return false;
    }
    return drive_8871_set_duty((int16_t)((int16_t)speed_percent * 10));
}

int16_t drive_8871_get_duty(void)
{
    return applied_duty;
}
