#ifndef CURRENT_SENSOR_H
#define CURRENT_SENSOR_H

#include <stdbool.h>
#include <stdint.h>

bool current_sensor_init(void);

bool current_sensor_read(float *current, float *bus_voltage);


#endif