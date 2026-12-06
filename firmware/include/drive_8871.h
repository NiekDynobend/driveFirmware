#ifndef DRIVE_8871_H
#define DRIVE_8871_H

#include <stdbool.h>
#include <stdint.h>

/* Initializes DRV8871 IN1 on PB0/TIM3_CH3 and IN2 on PB1/TIM3_CH4. */
bool drive_8871_init(void);

/* -100 is reverse, 0 coasts, and +100 is forward. */
bool drive_8871_set_speed(int8_t speed_percent);

/* Same in permille (-1000..1000), for the current controller. When the
   direction changes, the duty is first ramped down to 0 (blocks up to ~100 ms). */
bool drive_8871_set_duty(int16_t duty_permille);

/* The duty the motor gets now, permille. */
int16_t drive_8871_get_duty(void);

#endif