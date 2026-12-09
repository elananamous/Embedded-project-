/*
 * test_game_logic.c - PC unit tests for the game statechart (app/game_logic.c).
 * Every test drives game_step() with explicit inputs and checks the state and
 * the outputs the RTOS tasks would execute.
 */
#include <string.h>
#include "test_runner.h"
#include "game_logic.h"

static game_t g;
static game_outputs_t out;

/* One step at time t with the given inputs (everything else idle). */
static game_outputs_t step(uint32_t t, game_inputs_t in) {
    in.now_ms = t;
    out = game_step(&g, &in);
    return out;
}
#define IN(...) ((game_inputs_t){ __VA_ARGS__ })

/* Helpers that walk the game to a state, used as test set-up. */
static void to_welcome(void) {
    game_init(&g, 0);
    step(100, IN(.speak = true));
    step(200, IN(.clip_recorded = true));
    step(300, IN(.ai_result = AI_CORRECT));
}
static void to_adjust(uint32_t t) { to_welcome(); step(t, IN(.start = true)); }
static void to_hold(uint32_t t)   { to_adjust(t - 100); step(t, IN(.force_units = 180)); }

TEST(test_starts_locked_led_off) {
    game_init(&g, 0);
    step(10, IN(0));
    CHECK_EQ(g.state, GS_LOCKED);
    CHECK_EQ(out.led, LED_OFF);
}

TEST(test_speak_starts_recording) {
    game_init(&g, 0);
    step(100, IN(.speak = true));
    CHECK_EQ(g.state, GS_LISTENING);
    CHECK(out.start_recording);
    CHECK_EQ(out.led, LED_LISTEN);
    step(120, IN(0));
    CHECK(!out.start_recording);            /* one-shot */
}

TEST(test_clip_recorded_goes_recognising) {
    game_init(&g, 0);
    step(100, IN(.speak = true));
    step(2600, IN(.clip_recorded = true));
    CHECK_EQ(g.state, GS_RECOGNISING);
}

TEST(test_correct_unlocks) {
    to_welcome();
    CHECK_EQ(g.state, GS_WELCOME);
    CHECK_EQ(out.msg, MSG_NONE);
}

TEST(test_wrong_relocks_with_message) {
    game_init(&g, 0);
    step(100, IN(.speak = true));
    step(200, IN(.clip_recorded = true));
    step(300, IN(.ai_result = AI_WRONG));
    CHECK_EQ(g.state, GS_LOCKED);
    CHECK_EQ(out.msg, MSG_WRONG);
}

TEST(test_unclear_relocks_with_message) {
    game_init(&g, 0);
    step(100, IN(.speak = true));
    step(200, IN(.clip_recorded = true));
    step(300, IN(.ai_result = AI_UNCLEAR));
    CHECK_EQ(g.state, GS_LOCKED);
    CHECK_EQ(out.msg, MSG_UNCLEAR);
}

TEST(test_recognising_times_out) {
    game_init(&g, 0);
    step(500, IN(.speak = true));
    step(1000, IN(.clip_recorded = true));   /* RECOGNISING entered at t = 1000 */
    step(10999, IN(0));
    CHECK_EQ(g.state, GS_RECOGNISING);
    step(11000, IN(0));
    CHECK_EQ(g.state, GS_LOCKED);
    CHECK_EQ(out.msg, MSG_AI_OFFLINE);
}

TEST(test_speak_ignored_outside_locked) {
    to_welcome();
    step(400, IN(.speak = true));
    CHECK_EQ(g.state, GS_WELCOME);
    CHECK(!out.start_recording);
}

TEST(test_start_enters_adjust_red) {
    to_adjust(400);
    CHECK_EQ(g.state, GS_ADJUST);
    CHECK_EQ(out.led, LED_RED);
}

TEST(test_start_ignored_outside_welcome) {
    game_init(&g, 0);
    step(100, IN(.start = true));
    CHECK_EQ(g.state, GS_LOCKED);
}

TEST(test_arrow_moves_servo_in_adjust) {
    to_adjust(400);
    step(500, IN(.arrow = 1, .force_units = 20));
    CHECK_EQ(out.servo_dir, 1);
    step(600, IN(.arrow = -1, .force_units = 20));
    CHECK_EQ(out.servo_dir, -1);
    step(700, IN(.force_units = 20));
    CHECK_EQ(out.servo_dir, 0);
}

TEST(test_hold_needs_arrows_released) {
    to_adjust(400);
    step(500, IN(.arrow = 1, .force_units = 180));
    CHECK_EQ(g.state, GS_ADJUST);
    step(600, IN(.force_units = 180));
    CHECK_EQ(g.state, GS_HOLD);
    CHECK_EQ(out.led, LED_BLUE);
}

TEST(test_hold_success_after_5s) {
    to_hold(2000);
    step(6999, IN(.force_units = 182));
    CHECK_EQ(g.state, GS_HOLD);
    step(7000, IN(.force_units = 182));
    CHECK_EQ(g.state, GS_SUCCESS);
    CHECK(out.motor_release);
    CHECK_EQ(out.led, LED_GREEN);
    step(7020, IN(.force_units = 182));
    CHECK(!out.motor_release);              /* one-shot */
}

TEST(test_hold_tolerates_small_drift) {
    to_hold(2000);
    step(3000, IN(.force_units = 194));     /* 14 away: inside the hold tolerance of 15 */
    CHECK_EQ(g.state, GS_HOLD);
}

TEST(test_hold_fails_outside_tolerance) {
    to_hold(2000);
    step(3000, IN(.force_units = 196));     /* 16 away: outside */
    CHECK_EQ(g.state, GS_FAIL);
    CHECK(out.motor_fail);
    CHECK_EQ(out.led, LED_FAIL_FLASH);
    step(3020, IN(.force_units = 196));
    CHECK(!out.motor_fail);                 /* one-shot */
}

/* Drive into FAIL at exactly t = 0 + offset, for the failure-sequence tests. */
static void to_fail_at(uint32_t t) { to_hold(t - 100); step(t, IN(.force_units = 0)); }

TEST(test_fail_opens_after_5s_and_waits) {
    to_fail_at(1000);
    step(5999, IN(0));
    CHECK(!out.servo_open_fully);
    step(6000, IN(0));
    CHECK_EQ(g.state, GS_FAIL);
    CHECK(out.servo_open_fully);
    CHECK_EQ(out.msg, MSG_TRY_AGAIN);
    step(6020, IN(0));
    CHECK(!out.servo_open_fully);           /* one-shot */
    CHECK_EQ(g.state, GS_FAIL);
}

TEST(test_play_again_ignored_during_fail_sequence) {
    to_fail_at(1000);
    step(3000, IN(.play_again = true));
    CHECK_EQ(g.state, GS_FAIL);
}

TEST(test_play_again_after_fail_relocks) {
    to_fail_at(1000);
    step(6000, IN(0));
    step(7000, IN(.play_again = true));
    CHECK_EQ(g.state, GS_LOCKED);
    CHECK_EQ(out.msg, MSG_NONE);
    CHECK_EQ(out.led, LED_OFF);
}

TEST(test_success_waits_for_play_again) {
    to_hold(2000);
    step(7000, IN(.force_units = 180));     /* SUCCESS */
    step(17000, IN(0));
    CHECK_EQ(g.state, GS_SUCCESS);
    step(17100, IN(.play_again = true));
    CHECK_EQ(g.state, GS_LOCKED);
    CHECK(out.servo_open_fully);            /* let go of the crystal */
}

TEST(test_listening_times_out) {
    game_init(&g, 0);
    step(100, IN(.speak = true));
    step(5099, IN(0));
    CHECK_EQ(g.state, GS_LISTENING);
    step(5100, IN(0));                      /* no clip after 5 s: recording failed */
    CHECK_EQ(g.state, GS_LOCKED);
    CHECK_EQ(out.msg, MSG_UNCLEAR);
}

TEST(test_reset_button_relocks_from_hold) {
    to_hold(2000);
    step(3000, IN(.reset = true, .force_units = 180));
    CHECK_EQ(g.state, GS_LOCKED);
    CHECK_EQ(out.msg, MSG_NONE);
    CHECK_EQ(out.led, LED_OFF);
    CHECK(out.servo_open_fully);
    CHECK(out.motor_stop);
}

TEST(test_reset_button_works_during_fail_sequence) {
    to_fail_at(1000);
    step(2000, IN(.reset = true));          /* no need to wait the 5 s */
    CHECK_EQ(g.state, GS_LOCKED);
}

TEST(test_reset_in_locked_clears_message) {
    game_init(&g, 0);
    step(100, IN(.speak = true));
    step(200, IN(.clip_recorded = true));
    step(300, IN(.ai_result = AI_WRONG));
    step(400, IN(.reset = true));
    CHECK_EQ(g.state, GS_LOCKED);
    CHECK_EQ(out.msg, MSG_NONE);
}

TEST(test_reset_to_grip_skips_the_riddle) {
    game_init(&g, 0);                       /* from the locked riddle ... */
    step(100, IN(.reset_to_grip = true));
    CHECK_EQ(g.state, GS_ADJUST);           /* ... straight to the grip stage */
    CHECK_EQ(out.led, LED_RED);
    CHECK(out.servo_open_fully);
    CHECK(out.motor_stop);
}

TEST(test_reset_to_grip_from_fail) {
    to_fail_at(1000);
    step(1500, IN(.reset_to_grip = true));
    CHECK_EQ(g.state, GS_ADJUST);
    CHECK_EQ(out.msg, MSG_NONE);
}

TEST(test_hold_left_counts_down) {
    to_hold(1000);
    step(3000, IN(.force_units = 180));
    CHECK_EQ(out.hold_left_ms, 3000);
}

int main(void) {
    RUN(test_starts_locked_led_off);
    RUN(test_speak_starts_recording);
    RUN(test_clip_recorded_goes_recognising);
    RUN(test_correct_unlocks);
    RUN(test_wrong_relocks_with_message);
    RUN(test_unclear_relocks_with_message);
    RUN(test_recognising_times_out);
    RUN(test_speak_ignored_outside_locked);
    RUN(test_start_enters_adjust_red);
    RUN(test_start_ignored_outside_welcome);
    RUN(test_arrow_moves_servo_in_adjust);
    RUN(test_hold_needs_arrows_released);
    RUN(test_hold_success_after_5s);
    RUN(test_hold_tolerates_small_drift);
    RUN(test_hold_fails_outside_tolerance);
    RUN(test_fail_opens_after_5s_and_waits);
    RUN(test_play_again_ignored_during_fail_sequence);
    RUN(test_play_again_after_fail_relocks);
    RUN(test_success_waits_for_play_again);
    RUN(test_listening_times_out);
    RUN(test_reset_button_relocks_from_hold);
    RUN(test_reset_button_works_during_fail_sequence);
    RUN(test_reset_in_locked_clears_message);
    RUN(test_reset_to_grip_skips_the_riddle);
    RUN(test_reset_to_grip_from_fail);
    RUN(test_hold_left_counts_down);
    return test_summary();
}
