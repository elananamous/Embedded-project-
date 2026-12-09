/*
 * fsr.c - Force Sensing Resistor driver (see fsr.h).
 */
#include "fsr.h"
#include "pico/stdlib.h"
#include "hardware/adc.h"

#define FSR_OVERSAMPLE  8   /* conversions averaged per raw reading */

void fsr_init(fsr_t *f, uint gpio, float filter_alpha) {
    if (gpio < 26 || gpio > 28) {
        panic("fsr_init: GP%u is not an ADC pin (use 26-28)", gpio);
    }
    f->gpio = gpio;
    f->adc_input = gpio - 26;
    f->alpha = (filter_alpha > 0.0f && filter_alpha <= 1.0f) ? filter_alpha : 1.0f;
    f->raw_zero = 0;
    f->raw_full = 4095;
    f->units_max = 255;

    adc_init();             /* safe to call more than once at start-up */
    adc_gpio_init(gpio);    /* disable digital functions on the pin    */

    f->filtered = (float)fsr_read_raw(f);   /* start the filter at the real value */
}

void fsr_set_calibration(fsr_t *f, uint16_t raw_zero, uint16_t raw_full, uint16_t units_max) {
    if (raw_full <= raw_zero) raw_full = raw_zero + 1;   /* avoid divide by zero */
    f->raw_zero = raw_zero;
    f->raw_full = raw_full;
    f->units_max = units_max;
}

uint16_t fsr_read_raw(fsr_t *f) {
    adc_select_input(f->adc_input);
    uint32_t sum = 0;
    for (int i = 0; i < FSR_OVERSAMPLE; i++) {
        sum += adc_read();
    }
    return (uint16_t)(sum / FSR_OVERSAMPLE);
}

float fsr_update(fsr_t *f) {
    float raw = (float)fsr_read_raw(f);
    f->filtered += f->alpha * (raw - f->filtered);
    return f->filtered;
}

uint16_t fsr_to_units(const fsr_t *f, float raw) {
    if (raw <= (float)f->raw_zero) return 0;
    if (raw >= (float)f->raw_full) return f->units_max;
    float span = (float)(f->raw_full - f->raw_zero);
    return (uint16_t)((raw - (float)f->raw_zero) * (float)f->units_max / span + 0.5f);
}

uint16_t fsr_read_units(fsr_t *f) {
    return fsr_to_units(f, fsr_update(f));
}
