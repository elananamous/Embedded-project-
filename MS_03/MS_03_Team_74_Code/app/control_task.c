/*
 * control_task.c - The supervisor: runs the game statechart (game_logic.c).
 *
 * Every 20 ms:
 *   1. collect inputs: events from the web page / serial / audio task
 *      (g_event_queue) and the newest grip force (g_force_mailbox),
 *   2. call game_step(),
 *   3. turn its outputs into commands for the other tasks
 *      (g_actuator_queue, AUDIO_REC_REQ) - only when something changed,
 *   4. publish the status for the web page and the LCD.
 * The ORDER of the game (riddle before Start, hold before reward...) is
 * enforced here by the statechart, not by blocking loops.
 *
 * Priority 4 (highest of our tasks), period 20 ms: the decisions must happen
 * on time even while the display or the network are busy.
 *
 * Serial keys for bench tests without the web page / laptop:
 *   s speak   u AI correct   x AI wrong   ? AI unclear
 *   g start   c close (300 ms)   o open (300 ms)   z stop gripper   a play again
 *   r reset   h help
 * The reset button on GP14 does the same as 'r': back to the riddle from anywhere.
 */
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "FreeRTOS.h"
#include "task.h"
#include "app_ipc.h"
#include "config.h"
#include "button.h"

#define CONTROL_PERIOD_MS     20
#define AI_ONLINE_TIMEOUT_MS  3000   /* laptop counts as online if it polled recently */

static void send_cmd(act_cmd_type_t type, int8_t dir, led_mode_t led) {
    act_cmd_t c = { .type = type, .dir = dir, .led = led };
    if (xQueueSend(g_actuator_queue, &c, pdMS_TO_TICKS(5)) != pdTRUE)
        app_log("[CTRL] actuator queue full, command %d dropped\n", type);
}

/* Serial keys -> the same events the web page sends. */
static void serial_keys(void) {
    int c = getchar_timeout_us(0);
    if (c == PICO_ERROR_TIMEOUT) return;
    app_event_t ev = {0};
    switch (c) {
        case 's': ev.type = EV_SPEAK;                                        break;
        case 'u': ev.type = EV_AI_RESULT; ev.ai = AI_CORRECT; strcpy(ev.heard, "echo"); break;
        case 'x': ev.type = EV_AI_RESULT; ev.ai = AI_WRONG;   strcpy(ev.heard, "(serial)"); break;
        case '?': ev.type = EV_AI_RESULT; ev.ai = AI_UNCLEAR;                break;
        case 'g': ev.type = EV_START;                                        break;
        case 'c': ev.type = EV_ARROW; ev.arrow = 1;                          break;
        case 'o': ev.type = EV_ARROW; ev.arrow = -1;                         break;
        case 'z': ev.type = EV_ARROW; ev.arrow = 0;                          break;  /* stop now */
        case 'a': ev.type = EV_PLAY_AGAIN;                                   break;
        case 'r': ev.type = EV_RESET;                                        break;
        case 'h':
            app_log("keys: s speak, u/x/? AI correct/wrong/unclear, g start, "
                    "c/o close/open, z stop, a play again, r reset\n");
            return;
        default: return;
    }
    app_post_event(&ev);
}

void control_task(void *arg) {
    (void)arg;
    game_t game;
    game_init(&game, app_now_ms());
    button_t reset_btn;                 /* owned by this task: it is a game input */
    button_init(&reset_btn, PIN_BTN_RESET, BTN_RESET_ACTIVE_HIGH);

    char       heard[HEARD_MAX] = "";
    int8_t     arrow = 0;               /* arrow currently held          */
    uint32_t   arrow_until = 0;         /* released if no repeat by then */
    int8_t     sent_dir = 0;
    led_mode_t sent_led = (led_mode_t)-1;
    game_state_t prev_state = game.state;

    app_log("[CTRL] Neural Calibrator ready - press 'h' for serial keys\n");
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        uint32_t now = app_now_ms();
        serial_keys();

        /* 1. inputs */
        game_inputs_t in = { .now_ms = now };
        {   /* TEMPORARY diagnostic: log every raw level change on the button pin */
            static int last_level = -1;
            int level = gpio_get(PIN_BTN_RESET);
            if (level != last_level) { app_log("[BTN] GP%d raw level %d\n", PIN_BTN_RESET, level); last_level = level; }
        }
        /* debounced, once per press. BTN_RESET_TO_GRIP (config.h) = bench-test mode:
         * the button jumps straight to the grip stage instead of the riddle. */
        if (button_pressed_event(&reset_btn, now)) {
            if (BTN_RESET_TO_GRIP) in.reset_to_grip = true;
            else                   in.reset = true;
        }
        app_event_t ev;
        while (xQueueReceive(g_event_queue, &ev, 0) == pdTRUE) {
            switch (ev.type) {
            case EV_SPEAK:         in.speak = true;                         break;
            case EV_START:         in.start = true;                         break;
            case EV_PLAY_AGAIN:    in.play_again = true;                    break;
            case EV_RESET:         in.reset = true;                         break;
            case EV_CLIP_RECORDED: in.clip_recorded = true;                 break;
            case EV_ARROW:
                arrow = ev.arrow;                                           /* 0 = released */
                arrow_until = now + WEB_ARROW_TIMEOUT_MS;
                break;
            case EV_AI_RESULT:
                in.ai_result = ev.ai;
                strncpy(heard, ev.heard, HEARD_MAX - 1);
                heard[HEARD_MAX - 1] = '\0';
                break;
            }
        }
        /* Safety: the page repeats CLOSE/OPEN every 120 ms while held. If the
         * repeats stop (phone disconnected), the arrow releases by itself. */
        if (arrow != 0 && (int32_t)(now - arrow_until) >= 0) arrow = 0;
        if (in.reset || in.reset_to_grip) arrow = 0;             /* reset also releases the arrows */
        in.arrow = arrow;
        xQueuePeek(g_force_mailbox, &in.force_units, 0);

        /* 2. the statechart */
        game_outputs_t out = game_step(&game, &in);

        /* 3. outputs -> commands */
        if (out.start_recording) {
            heard[0] = '\0';
            xEventGroupSetBits(g_audio_events, AUDIO_REC_REQ);
        }
        if (game.state != GS_ADJUST) out.servo_dir = 0;           /* arrows only move it in ADJUST */
        if (out.servo_dir != sent_dir) { send_cmd(CMD_SERVO_DIR, out.servo_dir, LED_OFF); sent_dir = out.servo_dir; }
        if (out.servo_open_fully)      send_cmd(CMD_SERVO_OPEN, 0, LED_OFF);
        if (out.motor_stop)            send_cmd(CMD_MOTOR_STOP, 0, LED_OFF);
        if (out.motor_release)         send_cmd(CMD_MOTOR_RELEASE, 0, LED_OFF);
        if (out.motor_fail && FAIL_MOTOR_CUE) send_cmd(CMD_MOTOR_FAIL, 0, LED_OFF);  /* off: chute would drop a coin */
        if (out.led != sent_led)       { send_cmd(CMD_LED, 0, out.led); sent_led = out.led; }

        /* 4. status for the web page and LCD */
        app_status_t s;
        app_status_get(&s);
        bool ai_online = s.last_ai_poll_ms != 0 && now - s.last_ai_poll_ms < AI_ONLINE_TIMEOUT_MS;
        app_status_set_game(game.state, out.msg, out.led, in.force_units, out.hold_left_ms, ai_online, heard);

        if (in.reset || in.reset_to_grip)
            app_log("[CTRL] RESET -> %s\n", in.reset_to_grip ? "grip stage" : "riddle");
        if (game.state != prev_state) {
            app_log("[CTRL] %s -> %s (force %u)\n", game_state_name(prev_state),
                    game_state_name(game.state), in.force_units);
            prev_state = game.state;
        }
        vTaskDelayUntil(&last, pdMS_TO_TICKS(CONTROL_PERIOD_MS));
    }
}
