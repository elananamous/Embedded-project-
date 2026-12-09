/*
 * servo.h - Hobby servo driver (gripper actuator).
 *
 * Uses one hardware PWM channel at 50 Hz. The PWM counter is clocked at
 * 1 MHz, so one counter tick = 1 microsecond and the compare level is
 * simply the pulse width in microseconds (e.g. 1500 = centre).
 *
 * Software angle limits protect the gripper mechanism: every command is
 * clamped to [lower_limit_deg, upper_limit_deg].
 */
#ifndef SERVO_H
#define SERVO_H

#include <stdbool.h>
#include <stdint.h>
#include "pico/types.h"

typedef struct {
    uint     pin;
    uint     slice;            /* PWM slice driving this pin           */
    uint     channel;          /* PWM channel (A/B) within the slice   */
    uint16_t min_pulse_us;     /* pulse width at 0 degrees             */
    uint16_t max_pulse_us;     /* pulse width at 180 degrees           */
    float    lower_limit_deg;  /* software safety limits               */
    float    upper_limit_deg;
    float    angle_deg;        /* last commanded angle                 */
    bool     enabled;          /* false = no pulses, servo goes limp   */
} servo_t;

/* Set up PWM on `pin`. The servo starts enabled at the middle of its range. */
void  servo_init(servo_t *s, uint pin, uint16_t min_pulse_us, uint16_t max_pulse_us);

/* Restrict the reachable angle range (degrees, 0..180, any order). */
void  servo_set_limits(servo_t *s, float limit_a_deg, float limit_b_deg);

/* Move to an absolute angle (clamped to the limits). */
void  servo_set_angle(servo_t *s, float angle_deg);

/* Move by a relative amount (e.g. +1 / -1 from the web arrows).
 * Returns the new (clamped) angle. */
float servo_step(servo_t *s, float delta_deg);

float servo_get_angle(const servo_t *s);

/* true if the last command was clamped at a limit (or sits exactly on it). */
bool  servo_at_limit(const servo_t *s);

/* Enable/disable the pulse train. Disabled = servo stops holding torque. */
void  servo_enable(servo_t *s, bool on);

#endif /* SERVO_H */
