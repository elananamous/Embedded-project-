/*
 * game_logic.c - The game statechart (see game_logic.h).
 *
 * game_step() is a switch on the current state. Each case checks its exit
 * conditions; enter() switches state and records when it happened, so
 * timers are simply "now - entered_ms". Actions that must happen once
 * (record, motor sequences, open the gripper) are reported only in the step
 * that causes them, so the tasks never repeat them.
 */
#include <stdlib.h>
#include "game_logic.h"
#include "config.h"

static void enter(game_t *g, game_state_t s, uint32_t now) {
    g->state = s;
    g->entered_ms = now;
    g->fail_done = false;
}

void game_init(game_t *g, uint32_t now_ms) {
    enter(g, GS_LOCKED, now_ms);
    g->msg = MSG_NONE;
}

/* The LED colour belongs to the state (Project Description). */
static led_mode_t led_for(game_state_t s) {
    switch (s) {
        case GS_LISTENING: return LED_LISTEN;
        case GS_ADJUST:    return LED_RED;
        case GS_HOLD:      return LED_BLUE;
        case GS_SUCCESS:   return LED_GREEN;
        case GS_FAIL:      return LED_FAIL_FLASH;
        default:           return LED_OFF;
    }
}

game_outputs_t game_step(game_t *g, const game_inputs_t *in) {
    game_outputs_t out = {0};
    uint32_t now  = in->now_ms;
    uint32_t age  = now - g->entered_ms;
    int      err  = abs((int)in->force_units - GRIP_TARGET_UNITS);

    /* The station's reset button wins over everything: back to the riddle. */
    if (in->reset || in->reset_to_grip) {
        /* bench-test variant skips the riddle and starts the grip stage */
        enter(g, in->reset_to_grip ? GS_ADJUST : GS_LOCKED, now);
        g->msg = MSG_NONE;
        out.servo_open_fully = true;
        out.motor_stop = true;
        out.led = led_for(g->state);
        out.msg = MSG_NONE;
        return out;
    }

    switch (g->state) {
    case GS_LOCKED:
        if (in->speak) {
            enter(g, GS_LISTENING, now);
            g->msg = MSG_NONE;
            out.start_recording = true;
        }
        break;

    case GS_LISTENING:
        if (in->clip_recorded) {
            enter(g, GS_RECOGNISING, now);
        } else if (age >= CLIP_RECORD_TIMEOUT_MS) {   /* recording never finished */
            enter(g, GS_LOCKED, now);
            g->msg = MSG_UNCLEAR;
        }
        break;

    case GS_RECOGNISING:
        if (in->ai_result == AI_CORRECT) {
            enter(g, GS_WELCOME, now);
            g->msg = MSG_NONE;
        } else if (in->ai_result == AI_WRONG) {
            enter(g, GS_LOCKED, now);
            g->msg = MSG_WRONG;
        } else if (in->ai_result == AI_UNCLEAR) {
            enter(g, GS_LOCKED, now);
            g->msg = MSG_UNCLEAR;
        } else if (age >= AI_RESULT_TIMEOUT_MS) {      /* laptop never answered */
            enter(g, GS_LOCKED, now);
            g->msg = MSG_AI_OFFLINE;
        }
        break;

    case GS_WELCOME:
        if (in->start) enter(g, GS_ADJUST, now);
        break;

    case GS_ADJUST:
        if (in->arrow != 0) {
            out.servo_dir = in->arrow;                 /* player moves the gripper */
        } else if (err <= GRIP_TOL_ENTER) {
            enter(g, GS_HOLD, now);                    /* in zone and hands off */
        }
        break;

    case GS_HOLD:
        if (err > GRIP_TOL_HOLD) {                     /* wider tolerance: noise can't fail */
            enter(g, GS_FAIL, now);
            out.motor_fail = true;
        } else if (age >= GRIP_HOLD_TIME_MS) {
            enter(g, GS_SUCCESS, now);
            out.motor_release = true;
        }
        break;

    case GS_SUCCESS:
        if (in->play_again) {
            enter(g, GS_LOCKED, now);
            g->msg = MSG_NONE;
            out.servo_open_fully = true;               /* let go of the crystal */
        }
        break;

    case GS_FAIL:
        if (!g->fail_done && age >= FAIL_MOTOR_TIME_MS) {
            g->fail_done = true;                       /* CCW cue over: open, wait */
            g->msg = MSG_TRY_AGAIN;
            out.servo_open_fully = true;
        } else if (g->fail_done && in->play_again) {
            enter(g, GS_LOCKED, now);
            g->msg = MSG_NONE;
        }
        break;
    }

    out.led = led_for(g->state);
    out.msg = g->msg;
    if (g->state == GS_HOLD) {
        uint32_t held = now - g->entered_ms;
        out.hold_left_ms = held < GRIP_HOLD_TIME_MS ? GRIP_HOLD_TIME_MS - held : 0;
    }
    return out;
}

const char *game_state_name(game_state_t s) {
    static const char *const NAMES[] = { "locked", "listening", "recognising", "welcome",
                                         "adjust", "hold", "success", "fail" };
    return (unsigned)s < sizeof NAMES / sizeof NAMES[0] ? NAMES[s] : "?";
}
