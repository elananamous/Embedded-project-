/*
 * button.h - Debounced push-button driver (carried over from Milestone 1).
 *
 * Supports both logic types:
 *   positive logic (active-high): button to 3V3, internal pull-down
 *   negative logic (active-low) : button to GND, internal pull-up
 */
#ifndef BUTTON_H
#define BUTTON_H

#include <stdbool.h>
#include <stdint.h>
#include "pico/types.h"

#define BUTTON_DEBOUNCE_MS  20  /* reading must stay stable this long */

typedef struct {
    uint     pin;            /* GPIO number                          */
    bool     active_high;    /* true = positive logic                 */
    bool     stable_pressed; /* last accepted (debounced) state       */
    bool     last_raw;       /* last raw reading                      */
    uint32_t last_change_ms; /* time the raw reading last changed     */
} button_t;

/* Configure the GPIO and the matching pull resistor. */
void button_init(button_t *btn, uint pin, bool active_high);

/* Current debounced state (true = held down). Call button_pressed_event
 * regularly so the state stays up to date. */
bool button_is_pressed(const button_t *btn);

/* Update the debouncer; returns true exactly once per press. */
bool button_pressed_event(button_t *btn, uint32_t now_ms);

#endif /* BUTTON_H */
