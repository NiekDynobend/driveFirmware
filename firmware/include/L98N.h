#ifndef L98N_H
#define L98N_H

#include <stdbool.h>
#include <stdint.h>

/* Initializes ENA on PA0/TIM2_CH1 and IN1/IN2 on PB0/PB1 at 20 kHz. */
bool l98n_init(void);

/* -100 is reverse, 0 coasts, and +100 is forward. */
bool l98n_set_speed(int8_t speed_percent);

#endif
