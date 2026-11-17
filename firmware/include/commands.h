#include "uart.h"
#include "protocol.h"
#include "board.h"
#include <stdbool.h>

#ifndef COMMAND_H
#define COMMAND_H

void handle_command(const CanFrame*,
                    bool current_sensor_ready,
                    bool motor_driver_ready);


#endif