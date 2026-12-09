/*
 * dc_motor.c - Bidirectional DC motor driver (see dc_motor.h).
 */
#include "dc_motor.h"
#include "pico/stdlib.h"
#include "hardware/pwm.h"
#include "hardware/clocks.h"

/* 500 Hz: each PWM pulse is long enough to give full-voltage torque kicks,
 * so the small geared motor can turn slowly without stalling on gearbox
 * friction (at 20 kHz it stalled below ~50 %). Cost: a faint audible hum.
 * Lowest possible with WRAP 999: 125 MHz / (255.9 * 1000) = ~489 Hz. */
#define MOTOR_PWM_FREQ_HZ  20000u
#define MOTOR_PWM_WRAP     999u     /* 1000 steps -> 0.1% resolution */

/* Put a pin into PWM mode at 20 kHz with 0% duty. */
static void motor_pwm_pin_init(uint pin) {
    gpio_set_function(pin, GPIO_FUNC_PWM);
    uint slice = pwm_gpio_to_slice_num(pin);
    pwm_config cfg = pwm_get_default_config();
    float div = (float)clock_get_hz(clk_sys) /
                ((float)MOTOR_PWM_FREQ_HZ * (float)(MOTOR_PWM_WRAP + 1));
    pwm_config_set_clkdiv(&cfg, div);
    pwm_config_set_wrap(&cfg, MOTOR_PWM_WRAP);
    pwm_init(slice, &cfg, true);
    pwm_set_gpio_level(pin, 0);
}

/* Duty in percent -> compare level. 100% = WRAP+1 = output always high. */
static void motor_pwm_write(uint pin, uint8_t pct) {
    if (pct > 100) pct = 100;
    pwm_set_gpio_level(pin, (uint16_t)pct * (MOTOR_PWM_WRAP + 1) / 100);
}

static void motor_digital_pin_init(uint pin) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_OUT);
    gpio_put(pin, false);
}

/* Drive the H-bridge inputs for a given direction and speed. */
static void motor_apply(dc_motor_t *m, motor_dir_t dir, uint8_t pct) {
    if (pct > 100) pct = 100;
    m->dir = dir;
    m->speed_pct = (dir == MOTOR_STOPPED) ? 0 : pct;

    if (m->en_pin >= 0) {
        /* Style 1: IN1/IN2 = direction, EN = speed */
        switch (dir) {
            case MOTOR_CW:      gpio_put(m->in1, 1); gpio_put(m->in2, 0); break;
            case MOTOR_CCW:     gpio_put(m->in1, 0); gpio_put(m->in2, 1); break;
            case MOTOR_BRAKE:   gpio_put(m->in1, 1); gpio_put(m->in2, 1); break;
            case MOTOR_STOPPED:
            default:            gpio_put(m->in1, 0); gpio_put(m->in2, 0); break;
        }
        motor_pwm_write((uint)m->en_pin, m->speed_pct);
    } else {
        /* Style 2 (DRV8833 / L9110S): PWM on the inputs, "slow decay".
         * One input is held HIGH and the other is PWMed with (100 - pct)%,
         * so the bridge alternates between DRIVE and BRAKE (instead of
         * drive and coast). Speed then follows pct almost linearly and the
         * motor keeps its torque at low speeds (DRV8833 datasheet, 7.3.2). */
        switch (dir) {
            case MOTOR_CW:      motor_pwm_write(m->in1, 100); motor_pwm_write(m->in2, (uint8_t)(100 - pct)); break;
            case MOTOR_CCW:     motor_pwm_write(m->in1, (uint8_t)(100 - pct)); motor_pwm_write(m->in2, 100); break;
            case MOTOR_BRAKE:   motor_pwm_write(m->in1, 100); motor_pwm_write(m->in2, 100); break;
            case MOTOR_STOPPED:
            default:            motor_pwm_write(m->in1, 0);   motor_pwm_write(m->in2, 0);   break;
        }
    }
}

void motor_init(dc_motor_t *m, uint in1, uint in2, int en_pin) {
    m->in1 = in1;
    m->in2 = in2;
    m->en_pin = en_pin;

    if (en_pin >= 0) {
        motor_digital_pin_init(in1);
        motor_digital_pin_init(in2);
        motor_pwm_pin_init((uint)en_pin);
    } else {
        motor_pwm_pin_init(in1);
        motor_pwm_pin_init(in2);
    }
    motor_apply(m, MOTOR_STOPPED, 0);
}

void motor_cw(dc_motor_t *m, uint8_t speed_pct)  { motor_apply(m, MOTOR_CW, speed_pct); }
void motor_ccw(dc_motor_t *m, uint8_t speed_pct) { motor_apply(m, MOTOR_CCW, speed_pct); }
void motor_stop(dc_motor_t *m)                   { motor_apply(m, MOTOR_STOPPED, 0); }
void motor_brake(dc_motor_t *m)                  { motor_apply(m, MOTOR_BRAKE, 100); }

motor_dir_t motor_get_dir(const dc_motor_t *m)   { return m->dir; }
uint8_t     motor_get_speed(const dc_motor_t *m) { return m->speed_pct; }

const char *motor_dir_name(motor_dir_t dir) {
    switch (dir) {
        case MOTOR_CW:    return "CW";
        case MOTOR_CCW:   return "CCW";
        case MOTOR_BRAKE: return "BRAKE";
        default:          return "STOP";
    }
}
