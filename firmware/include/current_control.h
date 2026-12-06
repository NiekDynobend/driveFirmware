#ifndef CURRENT_CONTROL_H
#define CURRENT_CONTROL_H

#include <stdint.h>

/*
 * Current controller: a PI loop that turns a current setpoint into a PWM duty.
 * No hardware in here, so it can be tested on a PC (see test_host/).
 *
 * The setpoint is signed: the sign is the direction, the size is the current
 * the motor should draw. The INA219 only gives the size of the current (it sits
 * on the supply side), so the loop works on magnitudes and puts the sign back
 * on the duty.
 *
 * The gains are written in "fraction of the needed duty per step", so they do
 * not depend on the motor. The only motor number is its winding resistance,
 * which sets how much duty one ampere of error is worth:
 *     duty needed for an error e (A) = e * R / Vbus
 * The PC sends the resistance with every command. A wrong value only changes
 * how fast the loop reacts (too low: slow, too high: oscillates). Within a
 * factor of about 3 either way it is fine.
 */

#define CURRENT_CONTROL_MAX_MA 2500            /* the DRV8871 limits at about 2.7 A */
#define CURRENT_CONTROL_DEFAULT_RESISTANCE_OHM 10.0f
#define CURRENT_CONTROL_KP 0.10f               /* per step, on the error */
#define CURRENT_CONTROL_KI 0.10f               /* per step, added up */

typedef struct {
    int16_t setpoint_ma;     /* signed, 0 = coast */
    float resistance_ohm;
    float integral;          /* duty fraction, 0..1 */
} CurrentControl;

/* Starts the loop. present_duty_permille is what the motor gets right now, so
   switching from duty mode does not jump. resistance_10mohm: 0 = default. */
void current_control_start(CurrentControl *control, int16_t present_duty_permille,
                           int16_t setpoint_ma, uint16_t resistance_10mohm);

/* New setpoint while running. Changing direction or going to 0 clears the integral. */
void current_control_set(CurrentControl *control, int16_t setpoint_ma, uint16_t resistance_10mohm);

/* One step. measured_ma: size of the measured current (the sign is ignored).
   Returns the signed duty in permille (-1000..1000). */
int16_t current_control_update(CurrentControl *control, float measured_ma, float bus_voltage_v);

#endif
