#ifndef CURRENT_SENSOR_H
#define CURRENT_SENSOR_H

#include <stdbool.h>
#include <stdint.h>

bool current_sensor_init(void);

bool current_sensor_read(float *current, float *bus_voltage);

/* Shunt only: one I2C transaction instead of two. */
bool current_sensor_read_current(float *current);

/* fast = true: average 8 samples (4 ms) instead of 128 (68 ms). The current
   controller switches to fast while it runs. */
bool current_sensor_set_fast(bool fast);


#endif