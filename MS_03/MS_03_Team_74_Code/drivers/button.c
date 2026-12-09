/*
 * button.c - Debounced push-button driver (see button.h).
 */
#include "button.h"
#include "pico/stdlib.h"

void button_init(button_t *btn, uint pin, bool active_high) {
    btn->pin = pin;
    btn->active_high = active_high;
    btn->stable_pressed = false;
    btn->last_raw = false;
    btn->last_change_ms = 0;

    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
    if (active_high) {
        gpio_pull_down(pin);   /* released = 0, pressed = 1 */
    } else {
        gpio_pull_up(pin);     /* released = 1, pressed = 0 */
    }
}

/* Read the pin and convert to "is pressed", hiding the logic type. */
static bool button_read_raw(const button_t *btn) {
    bool level = gpio_get(btn->pin);
    return btn->active_high ? level : !level;
}

bool button_is_pressed(const button_t *btn) {
    return btn->stable_pressed;
}

bool button_pressed_event(button_t *btn, uint32_t now_ms) {
    bool raw = button_read_raw(btn);

    /* Raw reading changed: restart the stability timer */
    if (raw != btn->last_raw) {
        btn->last_raw = raw;
        btn->last_change_ms = now_ms;
    }

    /* Accept the new state only once it has been stable long enough */
    if ((now_ms - btn->last_change_ms) >= BUTTON_DEBOUNCE_MS &&
        raw != btn->stable_pressed) {
        btn->stable_pressed = raw;
        return raw;            /* true on press, false on release */
    }
    return false;
}
