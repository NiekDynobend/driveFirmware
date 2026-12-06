#include "encoder.h"
#include "stm32f1xx_hal.h"

/* Input filter for A and B (0x0 to 0xF). 0x6 = sample at timer clock / 4 and
   require 6 equal samples: 3 us at 8 MHz, 0.33 us at 72 MHz. This ignores
   short spikes from the motor without missing real edges. */
#define ENCODER_INPUT_FILTER 0x6U

typedef struct {
    TIM_HandleTypeDef htim;
    volatile bool ready;
    int8_t direction;          /* +1 or -1 */
    uint16_t last_raw;         /* hardware counter at the previous tick */
    int32_t position;          /* counts since start-up */
    int32_t window_counts;     /* counts in the current velocity window */
    int32_t velocity_cps;      /* counts per second, last full window */
} Encoder;

static Encoder encoders[ENCODER_COUNT];
static uint32_t window_ms;

/* Puts a timer in encoder mode (counts both edges of A and B) and starts it. */
static bool start_encoder_timer(Encoder *enc, TIM_TypeDef *instance, int8_t direction)
{
    enc->htim.Instance = instance;
    enc->htim.Init.Prescaler = 0U;
    enc->htim.Init.CounterMode = TIM_COUNTERMODE_UP;
    enc->htim.Init.Period = 0xFFFFU;   /* full 16-bit range, wrap handled in the tick */
    enc->htim.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    enc->htim.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;

    TIM_Encoder_InitTypeDef config = {0};
    config.EncoderMode = TIM_ENCODERMODE_TI12;   /* 4x: both edges of A and B */
    config.IC1Polarity = TIM_ICPOLARITY_RISING;
    config.IC1Selection = TIM_ICSELECTION_DIRECTTI;
    config.IC1Prescaler = TIM_ICPSC_DIV1;
    config.IC1Filter = ENCODER_INPUT_FILTER;
    config.IC2Polarity = TIM_ICPOLARITY_RISING;
    config.IC2Selection = TIM_ICSELECTION_DIRECTTI;
    config.IC2Prescaler = TIM_ICPSC_DIV1;
    config.IC2Filter = ENCODER_INPUT_FILTER;

    if (HAL_TIM_Encoder_Init(&enc->htim, &config) != HAL_OK) {
        return false;
    }
    if (HAL_TIM_Encoder_Start(&enc->htim, TIM_CHANNEL_ALL) != HAL_OK) {
        return false;
    }

    enc->direction = direction;
    enc->last_raw = (uint16_t)__HAL_TIM_GET_COUNTER(&enc->htim);
    enc->position = 0;
    enc->window_counts = 0;
    enc->velocity_cps = 0;
    enc->ready = true;   /* set last: the tick only touches ready encoders */
    return true;
}

static void init_input_pins(GPIO_TypeDef *port, uint32_t pins)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = pins;
    gpio.Mode = GPIO_MODE_INPUT;   /* timer inputs are plain inputs on the F1 */
    gpio.Pull = GPIO_PULLUP;       /* about 40 kOhm to 3.3 V, needed if the outputs are open-collector */
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(port, &gpio);
}

#if ENCODER1_ENABLED
static bool encoder1_init(void)
{
    __HAL_RCC_AFIO_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_TIM2_CLK_ENABLE();

    /* PA15 and PB3 are JTAG pins after reset. Switch JTAG off (SWD keeps
       working on PA13/PA14), then route TIM2 CH1 to PA15 and CH2 to PB3. */
    __HAL_AFIO_REMAP_SWJ_NOJTAG();
    __HAL_AFIO_REMAP_TIM2_PARTIAL_1();

    init_input_pins(GPIOA, GPIO_PIN_15);
    init_input_pins(GPIOB, GPIO_PIN_3);

    return start_encoder_timer(&encoders[ENCODER_1], TIM2, ENCODER1_DIRECTION);
}
#endif

#if ENCODER2_ENABLED
static bool encoder2_init(void)
{
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_TIM4_CLK_ENABLE();

    init_input_pins(GPIOB, GPIO_PIN_6 | GPIO_PIN_7);   /* TIM4 CH1, CH2, no remap */

    return start_encoder_timer(&encoders[ENCODER_2], TIM4, ENCODER2_DIRECTION);
}
#endif

bool encoder_init(void)
{
    bool ok = true;

#if ENCODER1_ENABLED
    ok = encoder1_init() && ok;
#endif
#if ENCODER2_ENABLED
    ok = encoder2_init() && ok;
#endif

    return ok;
}

bool encoder_is_ready(EncoderId id)
{
    return (id < ENCODER_COUNT) && encoders[id].ready;
}

bool encoder_read(EncoderId id, int32_t *position_counts, int16_t *velocity_cps)
{
    if (!encoder_is_ready(id) || position_counts == NULL || velocity_cps == NULL) {
        return false;
    }

    /* The tick writes these from an interrupt: block it briefly so position
       and velocity come from the same moment. */
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    int32_t position = encoders[id].position;
    int32_t velocity = encoders[id].velocity_cps;
    __set_PRIMASK(primask);

    if (velocity > INT16_MAX) {
        velocity = INT16_MAX;
    } else if (velocity < INT16_MIN) {
        velocity = INT16_MIN;
    }

    *position_counts = position;
    *velocity_cps = (int16_t)velocity;
    return true;
}

void encoder_tick_1ms(void)
{
    for (uint32_t i = 0U; i < ENCODER_COUNT; i++) {
        Encoder *enc = &encoders[i];
        if (!enc->ready) {
            continue;
        }

        /* Difference of two 16-bit counts, read as signed: correct across the
           0xFFFF -> 0 wrap, as long as fewer than 32768 counts pass per tick. */
        uint16_t raw = (uint16_t)__HAL_TIM_GET_COUNTER(&enc->htim);
        int32_t delta = (int16_t)(uint16_t)(raw - enc->last_raw);
        enc->last_raw = raw;

        delta *= enc->direction;
        enc->position += delta;
        enc->window_counts += delta;
    }

    window_ms++;
    if (window_ms >= ENCODER_VELOCITY_WINDOW_MS) {
        window_ms = 0U;
        for (uint32_t i = 0U; i < ENCODER_COUNT; i++) {
            Encoder *enc = &encoders[i];
            if (enc->ready) {
                enc->velocity_cps = enc->window_counts * (int32_t)(1000U / ENCODER_VELOCITY_WINDOW_MS);
                enc->window_counts = 0;
            }
        }
    }
}
