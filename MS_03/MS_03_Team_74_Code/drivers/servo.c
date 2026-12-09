/*
 * servo.c - Hobby servo driver (see servo.h).
 */
#include "servo.h"
#include "pico/stdlib.h"
#include "hardware/pwm.h"
#include "hardware/clocks.h"

#define SERVO_PERIOD_US   20000u   /* 50 Hz frame */
#define SERVO_TICK_HZ     1000000u /* 1 tick = 1 us */

static float clampf(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

/* Convert an angle into a pulse width and write it to the PWM channel. */
static void servo_write(servo_t *s) {
    if (!s->enabled) {
        pwm_set_chan_level(s->slice, s->channel, 0);
        return;
    }
    float span  = (float)(s->max_pulse_us - s->min_pulse_us);
    float pulse = (float)s->min_pulse_us + span * (s->angle_deg / 180.0f);
    pwm_set_chan_level(s->slice, s->channel, (uint16_t)(pulse + 0.5f));
}

void servo_init(servo_t *s, uint pin, uint16_t min_pulse_us, uint16_t max_pulse_us) {
    s->pin = pin;
    s->slice = pwm_gpio_to_slice_num(pin);
    s->channel = pwm_gpio_to_channel(pin);
    s->min_pulse_us = min_pulse_us;
    s->max_pulse_us = max_pulse_us;
    s->lower_limit_deg = 0.0f;
    s->upper_limit_deg = 180.0f;
    s->angle_deg = 90.0f;
    s->enabled = true;

    gpio_set_function(pin, GPIO_FUNC_PWM);

    /* Divide the system clock down to 1 MHz so levels are in microseconds.
     * Works for any clk_sys (125 MHz on RP2040, 150 MHz on RP2350). */
    pwm_config cfg = pwm_get_default_config();
    pwm_config_set_clkdiv(&cfg, (float)clock_get_hz(clk_sys) / (float)SERVO_TICK_HZ);
    pwm_config_set_wrap(&cfg, SERVO_PERIOD_US - 1);
    pwm_init(s->slice, &cfg, false);

    servo_write(s);
    pwm_set_enabled(s->slice, true);
}

void servo_set_limits(servo_t *s, float limit_a_deg, float limit_b_deg) {
    float lo = limit_a_deg < limit_b_deg ? limit_a_deg : limit_b_deg;
    float hi = limit_a_deg < limit_b_deg ? limit_b_deg : limit_a_deg;
    s->lower_limit_deg = clampf(lo, 0.0f, 180.0f);
    s->upper_limit_deg = clampf(hi, 0.0f, 180.0f);
    servo_set_angle(s, s->angle_deg);   /* re-clamp the current position */
}

void servo_set_angle(servo_t *s, float angle_deg) {
    s->angle_deg = clampf(angle_deg, s->lower_limit_deg, s->upper_limit_deg);
    servo_write(s);
}

float servo_step(servo_t *s, float delta_deg) {
    servo_set_angle(s, s->angle_deg + delta_deg);
    return s->angle_deg;
}

float servo_get_angle(const servo_t *s) {
    return s->angle_deg;
}

bool servo_at_limit(const servo_t *s) {
    return s->angle_deg <= s->lower_limit_deg || s->angle_deg >= s->upper_limit_deg;
}

void servo_enable(servo_t *s, bool on) {
    s->enabled = on;
    servo_write(s);
}
