/*
 * game_logic.h - The Neural Calibrator's game rules as one statechart.
 *
 * This module is PURE logic: no hardware, no FreeRTOS. control_task collects
 * the inputs (button presses from the web page, the FSR reading, the AI
 * verdict), calls game_step() every 20 ms, and sends the outputs to the tasks
 * that drive the servo, motor, LED and microphone. Because it has no hardware
 * dependencies it is unit-tested on the PC (tests/host/test_game_logic.c).
 *
 * States (same names as the Stateflow chart):
 *   LOCKED -> (Speak) LISTENING -> (clip recorded) RECOGNISING
 *       correct -> WELCOME | wrong / unclear / 10 s timeout -> LOCKED + message
 *   WELCOME -> (Start) ADJUST (red, arrows move the gripper)
 *   ADJUST -> (in zone, arrows released) HOLD (blue, 5 s)
 *   HOLD -> 5 s in zone -> SUCCESS (green, reward)  | leaves zone -> FAIL
 *   FAIL: red/yellow + motor CCW 5 s, then gripper opens, "TRY AGAIN"
 *   SUCCESS / FAIL (after its 5 s) -> PLAY AGAIN -> LOCKED
 *   any state -> reset button -> LOCKED (gripper opens, motor stops)
 */
#ifndef GAME_LOGIC_H
#define GAME_LOGIC_H

#include <stdbool.h>
#include <stdint.h>

typedef enum { GS_LOCKED, GS_LISTENING, GS_RECOGNISING, GS_WELCOME,
               GS_ADJUST, GS_HOLD, GS_SUCCESS, GS_FAIL } game_state_t;

typedef enum { AI_NONE, AI_CORRECT, AI_WRONG, AI_UNCLEAR } ai_result_t;

typedef enum { MSG_NONE, MSG_WRONG, MSG_UNCLEAR, MSG_AI_OFFLINE,
               MSG_TRY_AGAIN, MSG_SUCCESS } game_msg_t;

typedef enum { LED_OFF, LED_LISTEN, LED_RED, LED_BLUE, LED_GREEN,
               LED_FAIL_FLASH } led_mode_t;

/* Everything the game reacts to during one step. "One-shot" fields are true
 * only in the step where the event happened. */
typedef struct {
    uint32_t    now_ms;
    bool        speak;          /* Speak pressed (one-shot)                  */
    bool        start;          /* Start pressed (one-shot)                  */
    bool        play_again;     /* PLAY AGAIN after success/fail (one-shot)  */
    bool        reset;          /* reset button on the station (one-shot)    */
    bool        reset_to_grip;  /* bench test: reset straight to ADJUST      */
    int8_t      arrow;          /* -1 open, 0 none, +1 close (held)          */
    uint16_t    force_units;    /* latest FSR reading                        */
    bool        clip_recorded;  /* audio_task finished recording (one-shot)  */
    ai_result_t ai_result;      /* verdict from the laptop (one-shot)        */
} game_inputs_t;

/* What the tasks must do after this step. "Once" fields are true only in the
 * step that triggers the action. */
typedef struct {
    bool       start_recording;  /* audio_task: record a clip (once)         */
    int8_t     servo_dir;        /* -1 open, 0 hold, +1 close                */
    bool       servo_open_fully; /* gripper back to the open angle (once)    */
    bool       motor_release;    /* reward sequence, CW (once)               */
    bool       motor_fail;       /* failure cue, CCW 5 s (once)              */
    bool       motor_stop;       /* stop any motor sequence now (once)       */
    led_mode_t led;
    game_msg_t msg;              /* message for the web page                 */
    uint32_t   hold_left_ms;     /* HOLD countdown                           */
} game_outputs_t;

typedef struct {
    game_state_t state;
    uint32_t     entered_ms;     /* when the current state was entered       */
    game_msg_t   msg;
    bool         fail_done;      /* FAIL: 5 s sequence finished, gripper open */
} game_t;

void           game_init(game_t *g, uint32_t now_ms);
game_outputs_t game_step(game_t *g, const game_inputs_t *in);
const char    *game_state_name(game_state_t s);

#endif /* GAME_LOGIC_H */
