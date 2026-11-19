#include "board.h"
#include "frame.h"
#include "uart.h"
#include "commands.h"
#include "current_sensor.h"
#include "drive_8871.h"

int main(void)
{
    FrameDecoder decoder;
    CanFrame rx;
    uint8_t byte;

    board_init();
    uart_init();                      // was missing: USART1 is never set up
    bool current_sensor_ready = current_sensor_init();
    bool motor_driver_ready = drive_8871_init();
    init_frame_decoder(&decoder);

    while(1)
    {
        if(uart_read(&byte, 1)){                           // only when a byte arrived
            if(frameDecoderFeed(&decoder, byte) &&
               decodeFrame(decoder.buffer, &rx)){          // only when a full frame is in
                handle_command(&rx, current_sensor_ready, motor_driver_ready);
            }
        }
    }
}