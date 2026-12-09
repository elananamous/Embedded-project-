/*
 * actuator_task.c - Remote Grip Control + Reward Release + status LED.
 *
 * Owns the servo, the DC motor and the RGB LED; no other task touches them.
 * control_task sends commands through g_actuator_queue. Every 10 ms this task:
 *   1. applies the commands that arrived,
 *   2. moves the servo one step if an arrow is held (WEB_STEP_DEG per WEB_STEP_MS),
 *   3. advances the motor sequence (kick -> run -> brake -> stop),
 *   4. updates the LED flashing,
 *   5. publishes the servo angle and motor state for the web page.
 * Motor sequences are timed with the tick counter, not sleeps, so the LED keeps
 * flashing and the servo keeps responding during the 5 s failure cue.
 *
 * Priority 3, period 10 ms: 10 ms resolution keeps the timed coin release
 * (650 ms = half a turn) accurate to a few degrees.
 */
#include "FreeRTOS.h"
#include "task.h"
#include "app_ipc.h"
#include "config.h"
#include "servo.h"
#include "dc_motor.h"
#include "rgb_led.h"

#define ACTUATOR_PERIOD_MS 10
#define MOTOR_BRAKE_MS     200

typedef enum { SEQ_IDLE, SEQ_KICK, SEQ_RUN, SEQ_BRAKE } seq_phase_t;
typedef struct {
    seq_phase_t   phase;
    bool          ccw;
    uint8_t       speed;
    uint32_t      start_ms, run_until_ms, brake_until_ms;
    motor_state_t what;        /* for the web page */
} motor_seq_t;

static servo_t     gripper;
static dc_motor_t  motor;
static rgb_led_t   led;
static motor_seq_t seq;
static int8_t      servo_dir;
static uint32_t    last_step_ms;

static void motor_drive(bool ccw, uint8_t pct) {
    if (ccw) motor_ccw(&motor, pct); else motor_cw(&motor, pct);
}

/* Start a timed sequence: full-power kick, then `speed` until total_ms, then brake. */
static void motor_start_sequence(motor_state_t what, bool ccw, uint8_t speed, uint32_t total_ms, uint32_t now) {
    if (seq.phase != SEQ_IDLE) return;           /* finish the running one first */
    seq = (motor_seq_t){ .phase = SEQ_KICK, .ccw = ccw, .speed = speed, .start_ms = now,
                         .run_until_ms = now + total_ms, .brake_until_ms = now + total_ms + MOTOR_BRAKE_MS,
                         .what = what };
    motor_drive(ccw, 100);                       /* kick: overcome gearbox friction */
}

static void motor_update(uint32_t now) {
    switch (seq.phase) {
    case SEQ_KICK:
        if (now - seq.start_ms >= MOTOR_KICK_MS) { motor_drive(seq.ccw, seq.speed); seq.phase = SEQ_RUN; }
        break;
    case SEQ_RUN:
        if ((int32_t)(now - seq.run_until_ms) >= 0) { motor_brake(&motor); seq.phase = SEQ_BRAKE; }
        break;
    case SEQ_BRAKE:
        if ((int32_t)(now - seq.brake_until_ms) >= 0) {
            motor_stop(&motor); seq.phase = SEQ_IDLE; seq.what = MOTOR_STATE_STOPPED;
        }
        break;
    default:
        break;
    }
}

static void set_led(led_mode_t mode) {
    switch (mode) {
        case LED_LISTEN:     rgb_set_rgb(&led, 128, 0, 255);                   break; /* purple */
        case LED_RED:        rgb_set(&led, RGB_RED);                           break;
        case LED_BLUE:       rgb_set(&led, RGB_BLUE);                          break;
        case LED_GREEN:      rgb_set(&led, RGB_GREEN);                         break;
        case LED_FAIL_FLASH: rgb_flash(&led, RGB_RED, RGB_YELLOW, 200);        break;
        default:             rgb_off(&led);                                    break;
    }
}

static void apply(const act_cmd_t *c, uint32_t now) {
    switch (c->type) {
    case CMD_SERVO_DIR:     servo_dir = c->dir; last_step_ms = now;                        break;
    case CMD_SERVO_OPEN:    servo_dir = 0; servo_set_angle(&gripper, GRIP_OPEN_DEG);      break;
    case CMD_MOTOR_RELEASE: motor_start_sequence(MOTOR_STATE_RELEASE, false, MOTOR_REWARD_SPEED_PCT,
                                                 REWARD_MOTOR_TIME_MS, now);              break;
    case CMD_MOTOR_FAIL:    motor_start_sequence(MOTOR_STATE_FAIL, true, MOTOR_FAIL_SPEED_PCT,
                                                 FAIL_MOTOR_TIME_MS, now);                break;
    case CMD_MOTOR_STOP:    motor_stop(&motor); seq.phase = SEQ_IDLE;                     /* abort any sequence */
                            seq.what = MOTOR_STATE_STOPPED;                               break;
    case CMD_LED:           set_led(c->led);                                              break;
    }
}

void actuator_task(void *arg) {
    (void)arg;
    servo_init(&gripper, PIN_SERVO, SERVO_MIN_PULSE_US, SERVO_MAX_PULSE_US);
    servo_set_limits(&gripper, GRIP_OPEN_DEG, GRIP_CLOSED_DEG);
    servo_set_angle(&gripper, GRIP_OPEN_DEG);
    motor_init(&motor, PIN_MOTOR_IN1, PIN_MOTOR_IN2, PIN_MOTOR_EN);
    rgb_init(&led, PIN_RGB_R, PIN_RGB_G, PIN_RGB_B, RGB_COMMON_ANODE);
    seq.what = MOTOR_STATE_STOPPED;

    /* +1 if closing the gripper means a bigger angle */
    const float close_sign = (GRIP_CLOSED_DEG > GRIP_OPEN_DEG) ? 1.0f : -1.0f;
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        uint32_t now = app_now_ms();

        act_cmd_t c;
        while (xQueueReceive(g_actuator_queue, &c, 0) == pdTRUE) apply(&c, now);

        if (servo_dir != 0 && now - last_step_ms >= WEB_STEP_MS) {
            last_step_ms = now;
            servo_step(&gripper, close_sign * (float)servo_dir * WEB_STEP_DEG);   /* clamped to the limits */
        }
        motor_update(now);
        rgb_update(&led, now);
        app_status_set_actuators(servo_get_angle(&gripper), seq.what);

        vTaskDelayUntil(&last, pdMS_TO_TICKS(ACTUATOR_PERIOD_MS));
    }
}
