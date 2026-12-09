/*
 * rgb_led.c - RGB status LED driver (see rgb_led.h).
 */
#include "rgb_led.h"
#include "pico/stdlib.h"
#include "hardware/pwm.h"
#include "hardware/clocks.h"

#define RGB_PWM_FREQ_HZ  4000u   /* fast enough that no flicker is visible */
#define RGB_PWM_WRAP     255u    /* 8-bit brightness steps                 */

static void rgb_pwm_pin_init(uint pin) {
    gpio_set_function(pin, GPIO_FUNC_PWM);
    uint slice = pwm_gpio_to_slice_num(pin);
    pwm_config cfg = pwm_get_default_config();
    float div = (float)clock_get_hz(clk_sys) /
                ((float)RGB_PWM_FREQ_HZ * (float)(RGB_PWM_WRAP + 1));
    pwm_config_set_clkdiv(&cfg, div);
    pwm_config_set_wrap(&cfg, RGB_PWM_WRAP);
    pwm_init(slice, &cfg, true);
}

/* Write one colour channel. Brightness 255 maps to level 256 (= WRAP+1),
 * which keeps the output permanently high, i.e. truly fully on. */
static void rgb_write_channel(const rgb_led_t *led, uint pin, uint8_t value) {
    uint16_t level = (uint16_t)((uint32_t)value * (RGB_PWM_WRAP + 1) / 255u);
    if (led->common_anode) {
        level = (uint16_t)((RGB_PWM_WRAP + 1) - level);  /* LOW = lit */
    }
    pwm_set_gpio_level(pin, level);
}

static void rgb_show(rgb_led_t *led, rgb_color_t c) {
    led->current = c;
    rgb_write_channel(led, led->pins[0], c.r);
    rgb_write_channel(led, led->pins[1], c.g);
    rgb_write_channel(led, led->pins[2], c.b);
}

void rgb_init(rgb_led_t *led, uint pin_r, uint pin_g, uint pin_b, bool common_anode) {
    led->pins[0] = pin_r;
    led->pins[1] = pin_g;
    led->pins[2] = pin_b;
    led->common_anode = common_anode;
    led->flashing = false;

    /* Initialise all three first (pins may share a PWM slice), then turn off. */
    for (int i = 0; i < 3; i++) {
        rgb_pwm_pin_init(led->pins[i]);
    }
    rgb_show(led, RGB_OFF);
}

void rgb_set(rgb_led_t *led, rgb_color_t color) {
    led->flashing = false;
    rgb_show(led, color);
}

void rgb_set_rgb(rgb_led_t *led, uint8_t r, uint8_t g, uint8_t b) {
    rgb_set(led, (rgb_color_t){r, g, b});
}

void rgb_off(rgb_led_t *led) {
    rgb_set(led, RGB_OFF);
}

void rgb_flash(rgb_led_t *led, rgb_color_t a, rgb_color_t b, uint32_t half_period_ms) {
    led->flashing = true;
    led->flash_a = a;
    led->flash_b = b;
    led->flash_half_period_ms = half_period_ms;
    led->last_toggle_ms = to_ms_since_boot(get_absolute_time());
    led->flash_phase = false;
    rgb_show(led, a);
}

void rgb_update(rgb_led_t *led, uint32_t now_ms) {
    if (!led->flashing) return;
    if ((now_ms - led->last_toggle_ms) >= led->flash_half_period_ms) {
        led->last_toggle_ms = now_ms;
        led->flash_phase = !led->flash_phase;
        rgb_show(led, led->flash_phase ? led->flash_b : led->flash_a);
    }
}
