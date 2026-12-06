#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdint.h>


#define FRAME_SIZE 13
#define DATA_SIZE  8
/* ---------- message IDs (lower id = higher priority, like CAN) ---------- */
#define MSG_EMERGENCY   0x080u   /* drive -> PC */
#define MSG_STATUS      0x180u   /* drive -> PC */
#define MSG_COMMAND     0x200u   /* PC -> drive */
#define MSG_COMMAND_RESPONSE 0x201u /* drive -> PC */
#define MSG_CURRENT_REQUEST  0x300u /* PC -> drive */
#define MSG_CURRENT_RESPONSE 0x301u /* drive -> PC */
#define MSG_ENCODER_REQUEST  0x310u /* PC -> drive */
#define MSG_ENCODER_RESPONSE 0x311u /* drive -> PC */
#define MSG_PING        0x700u   /* PC -> drive */
#define MSG_PONG        0x701u   /* drive -> PC, echoes the ping counter */

/* ---------- PING / PONG, len 1 ----------
   byte 0 : counter (PC increments, drive echoes it back in PONG) */
#define PING_LEN            1

/* ---------- ENCODER_REQUEST / ENCODER_RESPONSE ----------
   Request len 1:
   byte 0   : encoder index (0 = motor 1, 1 = motor 2)
   Response len 8:
   byte 0   : status (0 = success, 1 = encoder not available,
                      2 = invalid request)
   byte 1   : encoder index echo
   byte 2-5 : position in counts since start-up, int32 little-endian
              (4 counts per encoder pulse; zero on error)
   byte 6-7 : velocity in counts per second, int16 little-endian,
              averaged over 10 ms (zero on error) */
#define ENCODER_REQUEST_LEN   1
#define ENCODER_RESPONSE_LEN  8
#define ENCODER_STATUS_OK              0u
#define ENCODER_STATUS_UNAVAILABLE     1u
#define ENCODER_STATUS_INVALID_REQUEST 2u

/* ---------- CURRENT_REQUEST / CURRENT_RESPONSE ----------
   Request len 0.
   Response len 5:
   byte 0   : status (0 = success, 1 = sensor unavailable/read error,
                      2 = invalid request)
   byte 1-2 : signed current in mA, little-endian (zero on error)
   byte 3-4 : bus voltage in mV, little-endian (zero on error) */
#define CURRENT_REQUEST_LEN   0
#define CURRENT_RESPONSE_LEN  5
#define CURRENT_STATUS_OK              0u
#define CURRENT_STATUS_SENSOR_ERROR    1u
#define CURRENT_STATUS_INVALID_REQUEST 2u

/* ---------- COMMAND (PC -> drive), len 4 ----------
   byte 0-1 : controlword (little endian)
   byte 2   : counter
   byte 3   : signed speed percentage (-100 to +100) */
#define COMMAND_LEN         4
#define CW_DISABLE          0x0000u   /* 0 = safe */
#define CW_ENABLE           0x0001u
#define CW_CURRENT_MODE     0x0002u   /* with CW_ENABLE: current control instead of duty cycle */

/* ---------- COMMAND in current mode (PC -> drive), len 8 ----------
   controlword = CW_ENABLE | CW_CURRENT_MODE
   byte 0-1 : controlword (little endian)
   byte 2   : counter
   byte 3   : reserved (0)
   byte 4-5 : current setpoint in mA, int16 little-endian. The sign is the
              direction, 0 coasts. Limited to +-2500 mA.
   byte 6-7 : motor winding resistance in units of 10 milliohm, uint16
              little-endian (0 = default 10 ohm). Only sets how fast the
              loop reacts. Send it with every command.
   The drive runs the loop itself (about every 5 ms) and keeps it up until a
   duty-cycle command or a disable arrives. No command for 1 s stops it.
   COMMAND_RESPONSE byte 2 is then the duty cycle the loop uses right now. */
#define COMMAND_LEN_CURRENT 8
#define CURRENT_MODE_TIMEOUT_MS 1000U

/* ---------- COMMAND_RESPONSE (drive -> PC), len 3 ----------
   byte 0 : status (0 = success, 1 = invalid command, 2 = motor driver error)
   byte 1 : counter echo
   byte 2 : applied signed speed percentage (zero on error). In current
            mode: the duty cycle of the controller at that moment. */
#define COMMAND_RESPONSE_LEN 3
#define COMMAND_STATUS_OK            0u
#define COMMAND_STATUS_INVALID       1u
#define COMMAND_STATUS_DRIVER_ERROR  2u
#define COMMAND_STATUS_SENSOR_ERROR  3u   /* current mode needs the current sensor */

/* ---------- STATUS (drive -> PC), len 5 ----------
   byte 0-1 : statusword
   byte 2-3 : error_code
   byte 4   : counter_echo (last command counter received) */
#define STATUS_LEN          5
#define SW_DISABLED         0x0000u
#define SW_ENABLED          0x0001u
#define SW_FAULT            0x0008u


typedef struct
{
    uint16_t id;
    uint8_t len;
    uint8_t data[8];
} CanFrame;

typedef struct
{
    uint16_t controlword;
    uint8_t counter;
    int8_t speed_percent;
    uint16_t statusword;
    uint16_t error_code;
    uint8_t counter_echo;
} Command;




#endif