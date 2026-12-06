#include "commands.h"
#include "protocol.h"
#include "uart_link.h"
#include "current_sensor.h"
#include "drive_8871.h"
#include "encoder.h"
#include "current_loop.h"
#include "board.h"

static void send_pong(uint8_t counter)
{
    CanFrame tx = { .id = MSG_PONG, .len = PING_LEN };
    tx.data[0] = counter;
    send_frame(&tx);
}

static void send_current_response(uint8_t status,
                                  int16_t current_ma,
                                  uint16_t bus_voltage_mv)
{
    CanFrame tx = { .id = MSG_CURRENT_RESPONSE, .len = CURRENT_RESPONSE_LEN };
    uint16_t encoded_current = (uint16_t)current_ma;

    tx.data[0] = status;
    tx.data[1] = (uint8_t)(encoded_current & 0xFFU);
    tx.data[2] = (uint8_t)(encoded_current >> 8);
    tx.data[3] = (uint8_t)(bus_voltage_mv & 0xFFU);
    tx.data[4] = (uint8_t)(bus_voltage_mv >> 8);
    send_frame(&tx);
}

static void send_encoder_response(uint8_t status,
                                  uint8_t index,
                                  int32_t position_counts,
                                  int16_t velocity_cps)
{
    CanFrame tx = { .id = MSG_ENCODER_RESPONSE, .len = ENCODER_RESPONSE_LEN };
    uint32_t encoded_position = (uint32_t)position_counts;
    uint16_t encoded_velocity = (uint16_t)velocity_cps;

    tx.data[0] = status;
    tx.data[1] = index;
    tx.data[2] = (uint8_t)(encoded_position & 0xFFU);
    tx.data[3] = (uint8_t)(encoded_position >> 8);
    tx.data[4] = (uint8_t)(encoded_position >> 16);
    tx.data[5] = (uint8_t)(encoded_position >> 24);
    tx.data[6] = (uint8_t)(encoded_velocity & 0xFFU);
    tx.data[7] = (uint8_t)(encoded_velocity >> 8);
    send_frame(&tx);
}

static void send_command_response(uint8_t status,
                                  uint8_t counter,
                                  int8_t applied_speed)
{
    CanFrame tx = { .id = MSG_COMMAND_RESPONSE, .len = COMMAND_RESPONSE_LEN };
    tx.data[0] = status;
    tx.data[1] = counter;
    tx.data[2] = (uint8_t)applied_speed;
    send_frame(&tx);
}

void handle_command(const CanFrame* rx,
                    bool current_sensor_ready,
                    bool motor_driver_ready)
{
    if (rx == NULL) {
        return;
    }

    

    switch(rx->id){
    case MSG_PING:
        if (rx->len == PING_LEN) {
            board_toggle_led();
            send_pong(rx->data[0]);
        }
        break;
    case MSG_COMMAND: {
        uint8_t counter = (rx->len >= 3U) ? rx->data[2] : 0U;
        if (rx->len != COMMAND_LEN && rx->len != COMMAND_LEN_CURRENT) {
            send_command_response(COMMAND_STATUS_INVALID, counter, 0);
            break;
        }

        uint16_t controlword = (uint16_t)rx->data[0] |
                              ((uint16_t)rx->data[1] << 8);

        if (controlword == (CW_ENABLE | CW_CURRENT_MODE)) {
            /* Current control: the loop in current_loop.c keeps it up. */
            if (rx->len != COMMAND_LEN_CURRENT) {
                send_command_response(COMMAND_STATUS_INVALID, counter, 0);
                break;
            }
            if (!motor_driver_ready) {
                send_command_response(COMMAND_STATUS_DRIVER_ERROR, counter, 0);
                break;
            }
            if (!current_sensor_ready) {
                send_command_response(COMMAND_STATUS_SENSOR_ERROR, counter, 0);
                break;
            }
            int16_t setpoint_ma = (int16_t)((uint16_t)rx->data[4] |
                                            ((uint16_t)rx->data[5] << 8));
            uint16_t resistance = (uint16_t)rx->data[6] |
                                  ((uint16_t)rx->data[7] << 8);
            if (!current_loop_start(setpoint_ma, resistance)) {
                send_command_response(COMMAND_STATUS_SENSOR_ERROR, counter, 0);
                break;
            }
            send_command_response(COMMAND_STATUS_OK, counter, current_loop_applied_percent());
            break;
        }

        /* Duty-cycle commands have 4 bytes; a disable may have 8. */
        if (rx->len != COMMAND_LEN && controlword != CW_DISABLE) {
            send_command_response(COMMAND_STATUS_INVALID, counter, 0);
            break;
        }
        int16_t requested_speed = (rx->data[3] < 0x80U)
            ? (int16_t)rx->data[3]
            : (int16_t)rx->data[3] - 0x100;
        if (requested_speed < -100 || requested_speed > 100) {
            send_command_response(COMMAND_STATUS_INVALID, counter, 0);
            break;
        }

        int8_t applied_speed = 0;
        if (controlword == CW_DISABLE || controlword == CW_ENABLE) {
            current_loop_stop();     /* leaving current mode (the duty is set just below) */
        }
        if (controlword == CW_DISABLE) {
            if (!motor_driver_ready || !drive_8871_set_speed(0)) {
                send_command_response(COMMAND_STATUS_DRIVER_ERROR, counter, 0);
                break;
            }
        } else if (controlword == CW_ENABLE) {
            if (!motor_driver_ready ||
                !drive_8871_set_speed((int8_t)requested_speed)) {
                send_command_response(COMMAND_STATUS_DRIVER_ERROR, counter, 0);
                break;
            }
            applied_speed = (int8_t)requested_speed;
        } else {
            send_command_response(COMMAND_STATUS_INVALID, counter, 0);
            break;
        }

        send_command_response(COMMAND_STATUS_OK, counter, applied_speed);
        break;
    }
    case MSG_ENCODER_REQUEST: {
        uint8_t index = (rx->len >= 1U) ? rx->data[0] : 0U;
        if (rx->len != ENCODER_REQUEST_LEN || index >= (uint8_t)ENCODER_COUNT) {
            send_encoder_response(ENCODER_STATUS_INVALID_REQUEST, index, 0, 0);
            break;
        }

        int32_t position_counts;
        int16_t velocity_cps;
        if (!encoder_read((EncoderId)index, &position_counts, &velocity_cps)) {
            send_encoder_response(ENCODER_STATUS_UNAVAILABLE, index, 0, 0);
            break;
        }

        send_encoder_response(ENCODER_STATUS_OK, index, position_counts, velocity_cps);
        break;
    }
    case MSG_CURRENT_REQUEST: {
        if (rx->len != CURRENT_REQUEST_LEN) {
            send_current_response(CURRENT_STATUS_INVALID_REQUEST, 0, 0);
            break;
        }

        if (!current_sensor_ready) {
            send_current_response(CURRENT_STATUS_SENSOR_ERROR, 0, 0);
            break;
        }

        float current;
        float bus_voltage;
        if (!current_sensor_read(&current, &bus_voltage)) {
            send_current_response(CURRENT_STATUS_SENSOR_ERROR, 0, 0);
            break;
        }

        float current_ma = current * 1000.0f;
        if (current_ma >= 0.0f) {
            current_ma += 0.5f;
        } else {
            current_ma -= 0.5f;
        }

        float bus_voltage_mv = bus_voltage * 1000.0f + 0.5f;
        send_current_response(CURRENT_STATUS_OK,
                              (int16_t)current_ma,
                              (uint16_t)bus_voltage_mv);
        break;
    }
    default:
        break;
    }
}