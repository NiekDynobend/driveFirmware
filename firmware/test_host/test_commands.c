/*
 * Test of the command handler on a PC, with the hardware replaced by stubs.
 *   gcc -I include test_host/test_commands.c src/commands.c -o test_commands && ./test_commands
 */
#include <stdio.h>
#include <string.h>
#include "commands.h"
#include "protocol.h"
#include "uart_link.h"
#include "current_sensor.h"
#include "drive_8871.h"
#include "encoder.h"
#include "current_loop.h"

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("FAILED line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

/* ---- stubs ---- */
static CanFrame sent;
static int sent_count;
bool send_frame(const CanFrame *f) { sent = *f; sent_count++; return true; }
void board_toggle_led(void) {}
bool encoder_read(EncoderId id, int32_t *p, int16_t *v) { (void)id; *p = 0; *v = 0; return false; }
bool current_sensor_read(float *c, float *v) { *c = 0; *v = 12; return true; }

static int8_t last_speed; static int speed_calls;
bool drive_8871_set_speed(int8_t s) { last_speed = s; speed_calls++; return true; }
static int loop_stops, loop_starts; static int16_t loop_ma; static uint16_t loop_res; static bool loop_start_ok = true;
void current_loop_stop(void) { loop_stops++; }
bool current_loop_start(int16_t ma, uint16_t res) { loop_starts++; loop_ma = ma; loop_res = res; return loop_start_ok; }
int8_t current_loop_applied_percent(void) { return 37; }

static void send_command(uint16_t cw, uint8_t counter, uint8_t speed, int len, int16_t ma, uint16_t res)
{
    CanFrame f = { .id = MSG_COMMAND, .len = (uint8_t)len };
    f.data[0] = (uint8_t)cw; f.data[1] = (uint8_t)(cw >> 8); f.data[2] = counter; f.data[3] = speed;
    f.data[4] = (uint8_t)((uint16_t)ma); f.data[5] = (uint8_t)((uint16_t)ma >> 8);
    f.data[6] = (uint8_t)res; f.data[7] = (uint8_t)(res >> 8);
    sent_count = 0; speed_calls = 0; loop_stops = 0; loop_starts = 0;
    handle_command(&f, true, true);
}

int main(void)
{
    /* current mode */
    send_command(CW_ENABLE | CW_CURRENT_MODE, 7, 0, COMMAND_LEN_CURRENT, -450, 1700);
    CHECK(sent_count == 1 && sent.id == MSG_COMMAND_RESPONSE);
    CHECK(sent.data[0] == COMMAND_STATUS_OK && sent.data[1] == 7 && (int8_t)sent.data[2] == 37);
    CHECK(loop_starts == 1 && loop_ma == -450 && loop_res == 1700 && speed_calls == 0);

    /* current mode with a 4-byte frame is invalid */
    send_command(CW_ENABLE | CW_CURRENT_MODE, 8, 0, COMMAND_LEN, 100, 0);
    CHECK(sent.data[0] == COMMAND_STATUS_INVALID && loop_starts == 0);

    /* sensor failed to start the loop */
    loop_start_ok = false;
    send_command(CW_ENABLE | CW_CURRENT_MODE, 9, 0, COMMAND_LEN_CURRENT, 100, 0);
    CHECK(sent.data[0] == COMMAND_STATUS_SENSOR_ERROR && sent.data[2] == 0);
    loop_start_ok = true;

    /* sensor not ready at all */
    {
        CanFrame f = { .id = MSG_COMMAND, .len = COMMAND_LEN_CURRENT };
        f.data[0] = CW_ENABLE | CW_CURRENT_MODE; f.data[2] = 10; f.data[4] = 100;
        loop_starts = 0; handle_command(&f, false, true);
        CHECK(sent.data[0] == COMMAND_STATUS_SENSOR_ERROR && loop_starts == 0);
        handle_command(&f, true, false);
        CHECK(sent.data[0] == COMMAND_STATUS_DRIVER_ERROR);
    }

    /* duty mode: stops the loop, sets the speed */
    send_command(CW_ENABLE, 11, (uint8_t)-30, COMMAND_LEN, 0, 0);
    CHECK(sent.data[0] == COMMAND_STATUS_OK && (int8_t)sent.data[2] == -30);
    CHECK(loop_stops == 1 && speed_calls == 1 && last_speed == -30);

    /* duty mode with 8 bytes is invalid (only the disable may be longer) */
    send_command(CW_ENABLE, 12, 20, COMMAND_LEN_CURRENT, 0, 0);
    CHECK(sent.data[0] == COMMAND_STATUS_INVALID && speed_calls == 0 && loop_stops == 0);

    /* disable, 4 and 8 bytes: stops the loop and the motor */
    send_command(CW_DISABLE, 13, 0, COMMAND_LEN, 0, 0);
    CHECK(sent.data[0] == COMMAND_STATUS_OK && sent.data[2] == 0 && loop_stops == 1 && last_speed == 0);
    send_command(CW_DISABLE, 14, 0, COMMAND_LEN_CURRENT, 0, 0);
    CHECK(sent.data[0] == COMMAND_STATUS_OK && loop_stops == 1 && last_speed == 0);

    /* wrong length, unknown control word */
    send_command(CW_ENABLE, 15, 0, 5, 0, 0);
    CHECK(sent.data[0] == COMMAND_STATUS_INVALID);
    send_command(0x0004, 16, 0, COMMAND_LEN, 0, 0);
    CHECK(sent.data[0] == COMMAND_STATUS_INVALID && speed_calls == 0);

    printf(failures == 0 ? "all checks passed\n" : "%d checks FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
