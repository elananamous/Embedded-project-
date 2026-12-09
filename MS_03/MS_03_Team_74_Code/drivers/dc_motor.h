/*
 * dc_motor.h - Bidirectional DC motor driver through an H-bridge
 *              (reward chute: CW = release reward, CCW = failure cue).
 *
 * Two wiring styles are supported, chosen by the en_pin argument:
 *
 *  1) Driver WITH an enable/PWM pin (TB6612FNG, L298N):  en_pin >= 0
 *       IN1/IN2 are plain digital outputs that select the direction,
 *       EN carries the speed PWM.
 *
 *  2) Driver WITHOUT an enable pin (L9110S, DRV8833):     en_pin < 0
 *       PWM is applied directly to IN1 (CW) or IN2 (CCW).
 *
 * The PWM runs at 20 kHz, above the audible range, so the motor does not whine.
 */
#ifndef DC_MOTOR_H
#define DC_MOTOR_H

#include <stdbool.h>
#include <stdint.h>
#include "pico/types.h"

typedef enum {
    MOTOR_STOPPED = 0,   /* coasting, outputs off       */
    MOTOR_CW,
    MOTOR_CCW,
    MOTOR_BRAKE          /* both terminals shorted      */
} motor_dir_t;

typedef struct {
    uint        in1;
    uint        in2;
    int         en_pin;      /* -1 = no enable pin (PWM on IN1/IN2) */
    motor_dir_t dir;
    uint8_t     speed_pct;   /* 0..100 */
} dc_motor_t;

void motor_init(dc_motor_t *m, uint in1, uint in2, int en_pin);

/* Speed is a duty cycle in percent (0..100). Most small motors need ~30%
 * before they start turning. */
void motor_cw(dc_motor_t *m, uint8_t speed_pct);
void motor_ccw(dc_motor_t *m, uint8_t speed_pct);
void motor_stop(dc_motor_t *m);    /* let it coast to a stop  */
void motor_brake(dc_motor_t *m);   /* active brake            */

motor_dir_t motor_get_dir(const dc_motor_t *m);
uint8_t     motor_get_speed(const dc_motor_t *m);
const char *motor_dir_name(motor_dir_t dir);

#endif /* DC_MOTOR_H */
