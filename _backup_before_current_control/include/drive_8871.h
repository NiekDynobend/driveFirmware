#ifndef DRIVE_8871_H
#define DRIVE_8871_H

#include <stdbool.h>
#include <stdint.h>

/* Initializes DRV8871 IN1 on PB0/TIM3_CH3 and IN2 on PB1/TIM3_CH4. */
bool drive_8871_init(void);

/* -100 is reverse, 0 coasts, and +100 is forward. */
bool drive_8871_set_speed(int8_t speed_percent);

#endif