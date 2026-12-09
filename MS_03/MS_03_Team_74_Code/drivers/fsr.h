/*
 * fsr.h - Force Sensing Resistor driver (grip force on the crystal).
 *
 * Circuit: 3V3 -> FSR -> ADC pin -> 10k -> GND.
 * More force = lower FSR resistance = higher voltage = higher ADC reading.
 *
 * Processing chain:
 *   raw        : average of several 12-bit ADC conversions (0..4095)
 *   filtered   : exponential moving average of raw (removes jitter)
 *   units      : filtered value mapped linearly onto 0..units_max using
 *                two calibration points (raw_zero, raw_full). The game's
 *                "180 +/- 5 units" target is expressed in these units.
 */
#ifndef FSR_H
#define FSR_H

#include <stdint.h>
#include "pico/types.h"

typedef struct {
    uint     gpio;        /* 26, 27 or 28 */
    uint     adc_input;   /* 0, 1 or 2    */
    float    alpha;       /* filter weight of the newest sample (0..1] */
    float    filtered;    /* filtered raw value */
    uint16_t raw_zero;    /* raw reading with no force       -> 0 units          */
    uint16_t raw_full;    /* raw reading with a firm squeeze -> units_max units  */
    uint16_t units_max;
} fsr_t;

void     fsr_init(fsr_t *f, uint gpio, float filter_alpha);
void     fsr_set_calibration(fsr_t *f, uint16_t raw_zero, uint16_t raw_full, uint16_t units_max);

uint16_t fsr_read_raw(fsr_t *f);                    /* one averaged reading, no filter */
float    fsr_update(fsr_t *f);                      /* read + filter, returns filtered raw */
uint16_t fsr_to_units(const fsr_t *f, float raw);   /* raw -> calibrated units */
uint16_t fsr_read_units(fsr_t *f);                  /* update + convert in one call */

#endif /* FSR_H */
