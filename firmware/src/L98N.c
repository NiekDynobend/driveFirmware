#include "L98N.h"
#include "stm32f1xx_hal.h"

#define L98N_PWM_FREQUENCY_HZ 20000U

#define L98N_PWM_GPIO_PORT GPIOA
#define L98N_PWM_GPIO_PIN GPIO_PIN_0

#define L98N_DIRECTION_GPIO_PORT GPIOB
#define L98N_IN1_GPIO_PIN GPIO_PIN_0
#define L98N_IN2_GPIO_PIN GPIO_PIN_1

static TIM_HandleTypeDef htim2;
static bool initialized;

bool l98n_init(void)
{
    initialized = false;

    __HAL_RCC_GPIOB_CLK_ENABLE();
    HAL_GPIO_WritePin(L98N_DIRECTION_GPIO_PORT,
                      L98N_IN1_GPIO_PIN | L98N_IN2_GPIO_PIN,
                      GPIO_PIN_RESET);

    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = L98N_IN1_GPIO_PIN | L98N_IN2_GPIO_PIN;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(L98N_DIRECTION_GPIO_PORT, &gpio);

    uint32_t timer_clock_hz = HAL_RCC_GetPCLK1Freq();
    if ((RCC->CFGR & RCC_CFGR_PPRE1) >= RCC_CFGR_PPRE1_DIV2) {
        timer_clock_hz *= 2U;
    }

    uint32_t timer_period = timer_clock_hz / L98N_PWM_FREQUENCY_HZ;
    if (timer_period == 0U || timer_period > 0x10000U) {
        return false;
    }

    htim2.Instance = TIM2;
    htim2.Init.Prescaler = 0U;
    htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim2.Init.Period = timer_period - 1U;
    htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;

    if (HAL_TIM_PWM_Init(&htim2) != HAL_OK) {
        return false;
    }

    TIM_OC_InitTypeDef output_compare = {0};
    output_compare.OCMode = TIM_OCMODE_PWM1;
    output_compare.Pulse = 0U;
    output_compare.OCPolarity = TIM_OCPOLARITY_HIGH;
    output_compare.OCFastMode = TIM_OCFAST_DISABLE;
    if (HAL_TIM_PWM_ConfigChannel(&htim2, &output_compare, TIM_CHANNEL_1) != HAL_OK) {
        return false;
    }

    if (HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_1) != HAL_OK) {
        return false;
    }

    initialized = true;
    return true;
}

bool l98n_set_speed(int8_t speed_percent)
{
    if (!initialized || speed_percent < -100 || speed_percent > 100) {
        return false;
    }

    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_1, 0U);

    GPIO_PinState in1_state = GPIO_PIN_RESET;
    GPIO_PinState in2_state = GPIO_PIN_RESET;
    if (speed_percent > 0) {
        in1_state = GPIO_PIN_SET;
    } else if (speed_percent < 0) {
        in2_state = GPIO_PIN_SET;
    }

    HAL_GPIO_WritePin(L98N_DIRECTION_GPIO_PORT, L98N_IN1_GPIO_PIN, in1_state);
    HAL_GPIO_WritePin(L98N_DIRECTION_GPIO_PORT, L98N_IN2_GPIO_PIN, in2_state);

    uint32_t speed_magnitude = (speed_percent < 0)
        ? (uint32_t)(-(int16_t)speed_percent)
        : (uint32_t)speed_percent;
    uint32_t pulse = ((htim2.Init.Period + 1U) * speed_magnitude) / 100U;
    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_1, pulse);

    return true;
}

void HAL_TIM_PWM_MspInit(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TIM2) {
        __HAL_RCC_TIM2_CLK_ENABLE();
        __HAL_RCC_GPIOA_CLK_ENABLE();

        GPIO_InitTypeDef gpio = {0};
        gpio.Pin = L98N_PWM_GPIO_PIN;
        gpio.Mode = GPIO_MODE_AF_PP;
        gpio.Pull = GPIO_NOPULL;
        gpio.Speed = GPIO_SPEED_FREQ_HIGH;
        HAL_GPIO_Init(L98N_PWM_GPIO_PORT, &gpio);
    }
}