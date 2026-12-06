#ifndef CURRENT_LOOP_H
#define CURRENT_LOOP_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Current control on the STM32: reads the current sensor about every 5 ms and
 * sets the PWM duty (see current_control.h for the maths).
 *
 * Starts with the first current-mode command, stays up on its own, and stops
 *  - on a duty-cycle or disable command (current_loop_stop),
 *  - when no current-mode command arrives for CURRENT_MODE_TIMEOUT_MS (the PC is gone),
 *  - when the sensor fails three times in a row (the fault stays until the next stop).
 * When it stops by itself the motor is coasted.
 */

/* Starts the loop, or gives it a new setpoint when it already runs.
   Returns false when the sensor cannot be switched to its fast mode or it failed before. */
bool current_loop_start(int16_t setpoint_ma, uint16_t resistance_10mohm);

/* Stops the loop and puts the sensor back in its slow mode. The duty stays as it is;
   the caller sets the new duty. Also clears a sensor fault. */
void current_loop_stop(void);

bool current_loop_active(void);

/* Duty of the loop in percent, -100..100. */
int8_t current_loop_applied_percent(void);

/* Call as often as possible from the main loop. */
void current_loop_poll(void);

#endif
