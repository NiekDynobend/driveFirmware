#include "board.h"
#include "frame.h"
#include "uart.h"
#include "commands.h"
#include "current_sensor.h"
#include "L98N.h"
#include "protocol.h"
#include "uart_link.h"

static void handle_ping(const CanFrame* rx)
{
    if (rx->len != PING_LEN) {
        return;
    }

    CanFrame response = { .id = MSG_PONG, .len = PING_LEN };
    response.data[0] = rx->data[0];
    send_frame(&response);
}

int main(void)
{
    FrameDecoder decoder;
    CanFrame rx;
    uint8_t byte;

    board_init();
    uart_init();                      // was missing: USART1 is never set up
    bool current_sensor_ready = current_sensor_init();
    bool motor_driver_ready = l98n_init();
    init_frame_decoder(&decoder);

    while(1)
    {
        if(uart_read(&byte, 1)){                           // only when a byte arrived
            if(frameDecoderFeed(&decoder, byte) &&
               decodeFrame(decoder.buffer, &rx)){          // only when a full frame is in
                board_toggle_led();
                if (rx.id == MSG_PING) {
                    handle_ping(&rx);
                } else {
                    handle_command(&rx, current_sensor_ready, motor_driver_ready);
                }
            }
        }
    }
}