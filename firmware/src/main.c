#include "board.h"
#include "frame.h"
#include "uart.h"
#include "commands.h"
#include "current_sensor.h"
#include "drive_8871.h"
#include "current_loop.h"
#include "encoder.h"
#include "stm32f1xx_hal.h"

/* Runs every 1 ms in the SysTick interrupt (called by HAL_SYSTICK_IRQHandler).
   Keep it short: periodic work that must not wait for the main loop. */
void HAL_SYSTICK_Callback(void)
{
    encoder_tick_1ms();
}

int main(void)
{
    FrameDecoder decoder;
    CanFrame rx;
    uint8_t byte;

    board_init();
    uart_init();                      // was missing: USART1 is never set up
    bool current_sensor_ready = current_sensor_init();
    bool motor_driver_ready = drive_8871_init();
    encoder_init();                   // each encoder's state is checked per request
    init_frame_decoder(&decoder);

    while(1)
    {
        current_loop_poll();                               // current control, when it runs
        if(uart_read(&byte, 1)){                           // only when a byte arrived
            if(frameDecoderFeed(&decoder, byte) &&
               decodeFrame(decoder.buffer, &rx)){          // only when a full frame is in
                handle_command(&rx, current_sensor_ready, motor_driver_ready);
            }
        }
    }
}