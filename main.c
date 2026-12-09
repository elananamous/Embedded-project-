/*
 * CSEN701 - Embedded Systems Architecture
 * Milestone 1: Set/Reset button system
 *
 * Description:
 *   Two push buttons control one LED.
 *     - ON button  -> uses POSITIVE logic (active-high):
 *                     one leg to the GPIO, the other leg to 3V3.
 *                     The internal pull-down keeps the pin LOW when released,
 *                     so a press reads as 1.
 *     - OFF button -> uses NEGATIVE logic (active-low):
 *                     one leg to the GPIO, the other leg to GND.
 *                     The internal pull-up keeps the pin HIGH when released,
 *                     so a press reads as 0.
 *   The LED keeps its last state (latched) until the other button is pressed.
 *
 * Wiring (Raspberry Pi Pico, physical pin numbers in brackets):
 *   GPIO 13 [17] -> 220-330 ohm resistor -> LED anode (long leg),
 *                   LED cathode (short leg) -> GND
 *   GPIO 14 [19] -> ON  button -> 3V3(OUT) [36]
 *   GPIO 15 [20] -> OFF button -> GND      [18]
 */

#include <stdio.h>
#include "pico/stdlib.h"

/* ---------------- Pin assignments ---------------- */
#define LED_PIN         13  // LED output
#define BTN_ON_PIN      14  // Positive-logic button (pressed = HIGH)
#define BTN_OFF_PIN     15  // Negative-logic button (pressed = LOW)

/* ---------------- Timing ---------------- */
#define DEBOUNCE_MS     20  // Time a reading must stay stable to be accepted
#define POLL_PERIOD_MS  5   // Main loop polling period

/* Simple debouncer state for one button */
typedef struct {
    uint     pin;            // GPIO number
    bool     active_high;    // true = positive logic, false = negative logic
    bool     stable_pressed; // Last accepted (debounced) state
    bool     last_raw;       // Last raw reading
    uint32_t last_change_ms; // Time the raw reading last changed
} button_t;

/*
 * Configure a GPIO as a button input with the pull resistor that matches
 * its logic type: pull-down for positive logic, pull-up for negative logic.
 */
static void button_init(button_t *btn, uint pin, bool active_high) {
    btn->pin = pin;
    btn->active_high = active_high;
    btn->stable_pressed = false;
    btn->last_raw = false;
    btn->last_change_ms = 0;

    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
    if (active_high) {
        gpio_pull_down(pin);   // Released = 0, pressed = 1
    } else {
        gpio_pull_up(pin);     // Released = 1, pressed = 0
    }
}

/* Read the pin and convert to "is pressed", hiding the logic type */
static bool button_read_raw(const button_t *btn) {
    bool level = gpio_get(btn->pin);
    return btn->active_high ? level : !level;
}

/*
 * Update the debouncer. Returns true only once per press
 * (on the released -> pressed transition).
 */
static bool button_pressed_event(button_t *btn, uint32_t now_ms) {
    bool raw = button_read_raw(btn);

    // Raw reading changed: restart the stability timer
    if (raw != btn->last_raw) {
        btn->last_raw = raw;
        btn->last_change_ms = now_ms;
    }

    // Accept the new state only after it stays stable for DEBOUNCE_MS
    if ((now_ms - btn->last_change_ms) >= DEBOUNCE_MS && raw != btn->stable_pressed) {
        btn->stable_pressed = raw;
        return raw;  // true on press, false on release
    }
    return false;
}

int main(void) {
    // Initialize USB serial for debug messages
    stdio_init_all();

    // Initialize LED as output, starting OFF
    gpio_init(LED_PIN);
    gpio_set_dir(LED_PIN, GPIO_OUT);
    gpio_put(LED_PIN, false);

    // Initialize both buttons with their logic types
    button_t btn_on, btn_off;
    button_init(&btn_on,  BTN_ON_PIN,  true);   // Positive logic
    button_init(&btn_off, BTN_OFF_PIN, false);  // Negative logic

    bool led_state = false;

    // Input -> Processing -> Output loop
    while (true) {
        uint32_t now = to_ms_since_boot(get_absolute_time());

        // Input + processing: detect debounced press events
        if (button_pressed_event(&btn_on, now) && !led_state) {
            led_state = true;
            printf("ON button pressed (positive logic) -> LED ON\r\n");
        }
        if (button_pressed_event(&btn_off, now) && led_state) {
            led_state = false;
            printf("OFF button pressed (negative logic) -> LED OFF\r\n");
        }

        // Output: drive the LED with the latched state
        gpio_put(LED_PIN, led_state);

        sleep_ms(POLL_PERIOD_MS);
    }
}
