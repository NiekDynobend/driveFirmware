#include "current_control.h"

static float absf(float x)
{
    return x < 0.0f ? -x : x;
}

static int16_t clamp_setpoint(int16_t setpoint_ma)
{
    if (setpoint_ma > CURRENT_CONTROL_MAX_MA) {
        return CURRENT_CONTROL_MAX_MA;
    }
    if (setpoint_ma < -CURRENT_CONTROL_MAX_MA) {
        return -CURRENT_CONTROL_MAX_MA;
    }
    return setpoint_ma;
}

static float resistance_from_wire(uint16_t resistance_10mohm)
{
    if (resistance_10mohm == 0U) {
        return CURRENT_CONTROL_DEFAULT_RESISTANCE_OHM;
    }
    return (float)resistance_10mohm * 0.01f;
}

void current_control_start(CurrentControl *control, int16_t present_duty_permille,
                           int16_t setpoint_ma, uint16_t resistance_10mohm)
{
    setpoint_ma = clamp_setpoint(setpoint_ma);
    control->setpoint_ma = setpoint_ma;
    control->resistance_ohm = resistance_from_wire(resistance_10mohm);

    /* Start from the duty the motor has now, if it already turns the same way. */
    const int same_direction = (setpoint_ma > 0 && present_duty_permille > 0) ||
                               (setpoint_ma < 0 && present_duty_permille < 0);
    control->integral = same_direction ? absf((float)present_duty_permille) / 1000.0f : 0.0f;
}

void current_control_set(CurrentControl *control, int16_t setpoint_ma, uint16_t resistance_10mohm)
{
    setpoint_ma = clamp_setpoint(setpoint_ma);
    if (setpoint_ma == 0 || (setpoint_ma < 0) != (control->setpoint_ma < 0)) {
        control->integral = 0.0f;
    }
    control->setpoint_ma = setpoint_ma;
    control->resistance_ohm = resistance_from_wire(resistance_10mohm);
}

int16_t current_control_update(CurrentControl *control, float measured_ma, float bus_voltage_v)
{
    if (control->setpoint_ma == 0) {
        control->integral = 0.0f;
        return 0;
    }

    const float voltage = bus_voltage_v < 4.0f ? 4.0f : bus_voltage_v;   /* never divide by ~0 */
    const float error_a = (absf((float)control->setpoint_ma) - absf(measured_ma)) / 1000.0f;
    const float step = error_a * control->resistance_ohm / voltage;      /* duty fraction */

    const float candidate = control->integral + CURRENT_CONTROL_KI * step;
    float duty = CURRENT_CONTROL_KP * step + candidate;

    /* Anti-windup: at a limit, only let the integral move away from it. */
    if (duty > 1.0f) {
        duty = 1.0f;
        if (step < 0.0f) {
            control->integral = candidate;
        }
    } else if (duty < 0.0f) {
        duty = 0.0f;
        if (step > 0.0f) {
            control->integral = candidate;
        }
    } else {
        control->integral = candidate;
    }
    if (control->integral > 1.0f) {
        control->integral = 1.0f;
    } else if (control->integral < 0.0f) {
        control->integral = 0.0f;
    }

    const int16_t permille = (int16_t)(duty * 1000.0f + 0.5f);
    return control->setpoint_ma < 0 ? (int16_t)-permille : permille;
}
