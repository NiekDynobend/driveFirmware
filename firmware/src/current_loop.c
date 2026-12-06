#include "current_loop.h"
#include "current_control.h"
#include "current_sensor.h"
#include "drive_8871.h"
#include "board.h"
#include "protocol.h"

#define LOOP_PERIOD_MS 5U            /* the sensor gives a new value every 4.26 ms */
#define BUS_VOLTAGE_EVERY 20U        /* read the bus voltage every 20th step (100 ms) */
#define MAX_READ_FAILURES 3U
#define DEFAULT_BUS_VOLTAGE_V 12.0f

static CurrentControl control;
static bool active;
static bool fault;                   /* the sensor failed: refuse to start until current_loop_stop() */
static uint32_t last_step_ms;
static uint32_t last_command_ms;
static float bus_voltage_v = DEFAULT_BUS_VOLTAGE_V;
static uint8_t steps_since_voltage;
static uint8_t read_failures;

/* Stops by itself: coast, slow sensor mode. */
static void stop_and_coast(bool sensor_fault)
{
    active = false;
    fault = sensor_fault;
    (void)drive_8871_set_duty(0);
    (void)current_sensor_set_fast(false);
}

bool current_loop_start(int16_t setpoint_ma, uint16_t resistance_10mohm)
{
    if (fault) {
        return false;
    }

    const uint32_t now = board_millis();
    if (!active) {
        if (!current_sensor_set_fast(true)) {
            return false;
        }
        current_control_start(&control, drive_8871_get_duty(), setpoint_ma, resistance_10mohm);
        bus_voltage_v = DEFAULT_BUS_VOLTAGE_V;
        steps_since_voltage = BUS_VOLTAGE_EVERY;   /* read the real voltage at the first step */
        read_failures = 0;
        last_step_ms = now;
        active = true;
    } else {
        current_control_set(&control, setpoint_ma, resistance_10mohm);
    }
    last_command_ms = now;
    return true;
}

void current_loop_stop(void)
{
    if (active) {
        active = false;
        (void)current_sensor_set_fast(false);
    }
    fault = false;
}

bool current_loop_active(void)
{
    return active;
}

int8_t current_loop_applied_percent(void)
{
    const int16_t duty = drive_8871_get_duty();
    return (int8_t)((duty >= 0 ? duty + 5 : duty - 5) / 10);
}

void current_loop_poll(void)
{
    if (!active) {
        return;
    }

    const uint32_t now = board_millis();
    if ((uint32_t)(now - last_command_ms) > CURRENT_MODE_TIMEOUT_MS) {
        stop_and_coast(false);
        return;
    }
    if ((uint32_t)(now - last_step_ms) < LOOP_PERIOD_MS) {
        return;
    }
    last_step_ms = now;

    float current_a;
    bool ok;
    if (++steps_since_voltage >= BUS_VOLTAGE_EVERY) {
        float voltage;
        ok = current_sensor_read(&current_a, &voltage);
        if (ok) {
            bus_voltage_v = voltage;
            steps_since_voltage = 0;
        }
    } else {
        ok = current_sensor_read_current(&current_a);
    }

    if (!ok) {
        if (++read_failures >= MAX_READ_FAILURES) {
            stop_and_coast(true);
        }
        return;
    }
    read_failures = 0;

    const int16_t duty = current_control_update(&control, current_a * 1000.0f, bus_voltage_v);
    (void)drive_8871_set_duty(duty);
}
