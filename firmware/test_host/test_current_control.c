/*
 * Test of the current controller on a PC, with a simple motor model.
 *   gcc -I include test_host/test_current_control.c src/current_control.c -lm -o test_current_control
 *   ./test_current_control
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "current_control.h"

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("FAILED line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

/* Brushed motor: L di/dt = d*V - R*i - ke*w, J dw/dt = kt*i - b*w - load.
   Integrated in 0.05 ms sub-steps. The sensor averages 8 samples of 0.532 ms: about a 4 ms box filter. */
typedef struct {
    double r, l, ke, kt, j, b, load;
    double i, w;
    double history[8];
    int hist_pos;
    int sub;
} Motor;

static void motor_init(Motor *m, double r, double target_a)
{
    m->r = r;
    m->l = (r * 4e-4 > 1e-3) ? r * 4e-4 : 1e-3;
    m->ke = 0.3;
    m->kt = 0.3;
    m->b = 0.01;
    m->j = 5e-4;
    m->load = m->kt * target_a * 0.6;      /* 60 % of the target current is load, the rest is speed-dependent friction */
    m->i = 0;
    m->w = 0;
    m->hist_pos = 0;
    m->sub = 0;
    for (int k = 0; k < 8; k++) m->history[k] = 0;
}

/* Advance 0.05 ms with a signed duty in -1..1 at supply v. */
static void motor_step(Motor *m, double duty, double v)
{
    const double dt = 0.00005;
    const double di = (duty * v - m->r * m->i - m->ke * m->w) / m->l;
    double next = m->i + di * dt;
    if (duty == 0.0 && next < 0.0) next = 0.0;           /* a coasting motor cannot reverse its current (diodes) */
    m->i = next;
    const double torque = m->kt * m->i - m->b * m->w - (m->w > 0 ? m->load : 0.0);
    m->w += torque / m->j * dt;
    if (m->w < 0) m->w = 0;
    if (++m->sub == 10) {                                  /* every 0.5 ms one sensor sample */
        m->sub = 0;
        m->history[m->hist_pos] = m->i < 0 ? -m->i : m->i;
        m->hist_pos = (m->hist_pos + 1) % 8;
    }
}

static double sensor(const Motor *m)
{
    double sum = 0;
    for (int k = 0; k < 8; k++) sum += m->history[k];
    return sum / 8.0 * 1000.0;     /* mA, magnitude */
}

/* Runs the loop (5 ms per step) and returns the mean sensed current over the last second. */
static double run(Motor *m, CurrentControl *c, double seconds, double v, double *worst_overshoot_ma, double *settle_s,
                  double target_ma)
{
    const int steps = (int)(seconds / 0.005);
    double mean = 0; int n = 0;
    double worst = 0;
    *settle_s = -1;
    for (int s = 0; s < steps; s++) {
        const double t = s * 0.005;
        const double measured = sensor(m);
        const int16_t duty = current_control_update(c, (float)measured, (float)v);
        for (int k = 0; k < 100; k++) motor_step(m, duty / 1000.0, v);   /* 100 x 0.05 ms = 5 ms */
        const double now_ma = sensor(m);
        if (now_ma - target_ma > worst) worst = now_ma - target_ma;
        if (*settle_s < 0 && fabs(now_ma - target_ma) < 0.1 * target_ma) *settle_s = t;
        if (t > seconds - 1.0) { mean += now_ma; n++; }
    }
    *worst_overshoot_ma = worst;
    return mean / n;
}

int main(void)
{
    /* Motors from small (50 ohm) to the FIT0186 class (1.7 ohm), and the controller told R = 10 ohm
       (the default), so the loop gain is off by a factor 0.2 .. 6 on purpose. */
    const double resistances[] = { 50.0, 20.0, 10.0, 5.0, 3.0, 1.7 };
    for (int idx = 0; idx < 6; idx++) {
        const double r = resistances[idx];
        const double target = r > 5 ? 100.0 : 800.0;
        Motor m;
        motor_init(&m, r, target / 1000.0);
        CurrentControl c;
        current_control_start(&c, 0, (int16_t)target, 0);   /* resistance 0 = default 10 ohm */
        double over, settle;
        const double mean = run(&m, &c, 6.0, 12.0, &over, &settle, target);
        printf("R=%5.1f ohm  target %5.0f mA  mean %7.1f mA  overshoot %6.1f mA  within 10%% after %.2f s\n",
               r, target, mean, over, settle);
        CHECK(fabs(mean - target) < 0.03 * target);
        CHECK(over < 0.5 * target);
        CHECK(settle >= 0 && settle < 3.0);
    }

    /* The right resistance must be fast. */
    {
        Motor m; motor_init(&m, 20.0, 0.15);
        CurrentControl c; current_control_start(&c, 0, 150, 2000);   /* 20.00 ohm */
        double over, settle;
        const double mean = run(&m, &c, 3.0, 12.0, &over, &settle, 150.0);
        printf("R=20 ohm told 20 ohm: mean %.1f mA overshoot %.1f settle %.2f s\n", mean, over, settle);
        CHECK(fabs(mean - 150.0) < 4.0);
        CHECK(settle >= 0 && settle < 0.5);
    }

    /* Reverse direction: the sign goes onto the duty. */
    {
        CurrentControl c; current_control_start(&c, 0, -300, 0);
        const int16_t duty = current_control_update(&c, 0.0f, 12.0f);
        CHECK(duty < 0);
        current_control_set(&c, 300, 0);
        CHECK(c.integral == 0.0f);                        /* direction change clears the integral */
        CHECK(current_control_update(&c, 0.0f, 12.0f) > 0);
    }

    /* Zero setpoint coasts and clears the integral. */
    {
        CurrentControl c; current_control_start(&c, 500, 200, 0);
        CHECK(c.integral > 0.49f && c.integral < 0.51f);  /* bumpless start from the present duty */
        current_control_set(&c, 0, 0);
        CHECK(current_control_update(&c, 100.0f, 12.0f) == 0);
        CHECK(c.integral == 0.0f);
    }

    /* Start in the other direction than the present duty: no bumpless carry-over. */
    {
        CurrentControl c; current_control_start(&c, 500, -200, 0);
        CHECK(c.integral == 0.0f);
    }

    /* Setpoint limit. */
    {
        CurrentControl c; current_control_start(&c, 0, 30000, 0);
        CHECK(c.setpoint_ma == CURRENT_CONTROL_MAX_MA);
        current_control_set(&c, -30000, 0);
        CHECK(c.setpoint_ma == -CURRENT_CONTROL_MAX_MA);
    }

    /* Saturation: the motor cannot reach the current (stalled against a huge load is not modelled; the sensor
       just reports 0). The duty must stop at 1000 permille and recover at once when the sensor catches up. */
    {
        CurrentControl c; current_control_start(&c, 0, 2000, 0);
        int16_t duty = 0;
        for (int s = 0; s < 2000; s++) duty = current_control_update(&c, 0.0f, 12.0f);
        CHECK(duty == 1000);
        CHECK(c.integral <= 1.0f);
        duty = current_control_update(&c, 3000.0f, 12.0f);      /* far above the setpoint */
        CHECK(duty < 1000);
        for (int s = 0; s < 40; s++) duty = current_control_update(&c, 3000.0f, 12.0f);
        CHECK(duty < 700);                                      /* backs off within 200 ms: no windup */
    }

    /* Low supply voltage must not divide by zero. */
    {
        CurrentControl c; current_control_start(&c, 0, 100, 0);
        const int16_t duty = current_control_update(&c, 0.0f, 0.0f);
        CHECK(duty >= 0 && duty <= 1000);
    }

    printf(failures == 0 ? "all checks passed\n" : "%d checks FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
