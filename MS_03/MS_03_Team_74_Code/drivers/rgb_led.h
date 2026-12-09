/*
 * rgb_led.h - RGB status LED driver (3 PWM channels, 8-bit per colour).
 *
 * Status colours used by the Neural Calibrator:
 *   RED    = Adjustment mode
 *   BLUE   = Hold mode
 *   GREEN  = Success
 *   RED/YELLOW flashing = Error cue
 *
 * Works with common-cathode LEDs (common pin to GND) and common-anode LEDs
 * (common pin to 3V3). For common anode the logic is inverted: the GPIO
 * must go LOW to light the LED (negative logic), which the driver handles.
 *
 * Flashing is non-blocking: call rgb_update() from the main loop.
 */
#ifndef RGB_LED_H
#define RGB_LED_H

#include <stdbool.h>
#include <stdint.h>
#include "pico/types.h"

typedef struct {
    uint8_t r, g, b;
} rgb_color_t;

#define RGB_OFF     ((rgb_color_t){  0,   0,   0})
#define RGB_RED     ((rgb_color_t){255,   0,   0})
#define RGB_GREEN   ((rgb_color_t){  0, 255,   0})
#define RGB_BLUE    ((rgb_color_t){  0,   0, 255})
#define RGB_YELLOW  ((rgb_color_t){255, 160,   0})  /* green toned down: looks yellower */
#define RGB_WHITE   ((rgb_color_t){255, 255, 255})

typedef struct {
    uint        pins[3];         /* R, G, B */
    bool        common_anode;
    rgb_color_t current;         /* colour currently shown */
    /* flashing state */
    bool        flashing;
    rgb_color_t flash_a, flash_b;
    uint32_t    flash_half_period_ms;
    uint32_t    last_toggle_ms;
    bool        flash_phase;     /* false = showing a, true = showing b */
} rgb_led_t;

void rgb_init(rgb_led_t *led, uint pin_r, uint pin_g, uint pin_b, bool common_anode);

/* Show a solid colour (cancels any flashing). */
void rgb_set(rgb_led_t *led, rgb_color_t color);
void rgb_set_rgb(rgb_led_t *led, uint8_t r, uint8_t g, uint8_t b);
void rgb_off(rgb_led_t *led);

/* Alternate between two colours, each shown for half_period_ms. */
void rgb_flash(rgb_led_t *led, rgb_color_t a, rgb_color_t b, uint32_t half_period_ms);

/* Advance the flashing animation; call every loop iteration. */
void rgb_update(rgb_led_t *led, uint32_t now_ms);

#endif /* RGB_LED_H */
