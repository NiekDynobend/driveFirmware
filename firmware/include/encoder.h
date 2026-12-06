#ifndef ENCODER_H
#define ENCODER_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Quadrature encoder readout using the timers' hardware encoder mode.
 *
 * The timer counts every edge on both A and B (4x decoding) and works out the
 * direction itself, so no CPU time or interrupt is spent per pulse.
 * encoder_tick_1ms() turns the 16-bit hardware counter into a 32-bit position
 * and a velocity. Call it every millisecond (from SysTick).
 *
 * Pins:
 *   Encoder 1: TIM2 partial remap 1, A = PA15, B = PB3 (both 5 V tolerant).
 *              JTAG is switched off to free these pins; SWD (PA13, PA14) stays on.
 *   Encoder 2: TIM4, A = PB6, B = PB7 (both 5 V tolerant).
 *              Off for now: on the Blue Pill setup the INA219 uses PB6/PB7 (I2C1).
 *
 * Units: position in counts (4 per encoder pulse), velocity in counts per second.
 * Converting to rpm is left to the Pi, because the counts per output revolution
 * depend on the motor and must be measured.
 */

#define ENCODER1_ENABLED 1
#define ENCODER2_ENABLED 0

/* Set to -1 if the count goes down when the motor turns forward. */
#define ENCODER1_DIRECTION 1
#define ENCODER2_DIRECTION 1

/* Velocity = counts in this window, scaled to counts per second.
   10 ms gives a resolution of 100 counts/s. Must divide 1000. */
#define ENCODER_VELOCITY_WINDOW_MS 10U

typedef enum {
    ENCODER_1 = 0,
    ENCODER_2 = 1,
    ENCODER_COUNT
} EncoderId;

/* Initializes all enabled encoders. Returns false if an enabled one failed. */
bool encoder_init(void);

/* True if this encoder is enabled and initialized. */
bool encoder_is_ready(EncoderId id);

/* Position since start-up and velocity over the last window.
   Returns false if the encoder is not ready. */
bool encoder_read(EncoderId id, int32_t *position_counts, int16_t *velocity_cps);

/* Call every 1 ms, from the SysTick interrupt. */
void encoder_tick_1ms(void);

#endif
