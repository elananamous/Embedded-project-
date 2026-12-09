/*
 * mic.c - INMP441 digital I2S microphone driver (see mic.h).
 */
#include "mic.h"
#include <math.h>
#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "mic_i2s.pio.h"          /* generated from mic_i2s.pio by pioasm */

#define PIO_CYCLES_PER_SAMPLE  128.0f   /* 64 SCK periods x 2 instructions */

void mic_init(mic_t *m, uint sck_pin, uint ws_pin, uint sd_pin, uint32_t sample_rate_hz) {
    if (ws_pin != sck_pin + 1) {
        panic("mic_init: WS (GP%u) must be the pin after SCK (GP%u)", ws_pin, sck_pin);
    }
    m->pio = pio0;
    m->sm = (uint)pio_claim_unused_sm(m->pio, true);
    m->sck_pin = sck_pin;
    m->ws_pin = ws_pin;
    m->sd_pin = sd_pin;
    m->sample_rate_hz = sample_rate_hz;

    uint offset = pio_add_program(m->pio, &mic_i2s_program);
    pio_sm_config c = mic_i2s_program_get_default_config(offset);

    sm_config_set_sideset_pins(&c, sck_pin);          /* SCK, WS */
    sm_config_set_in_pins(&c, sd_pin);                /* SD      */
    /* shift left = MSB first; manual push (push noblock in the program) */
    sm_config_set_in_shift(&c, false, false, 32);
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_RX);    /* 8-word RX FIFO */
    sm_config_set_clkdiv(&c, (float)clock_get_hz(clk_sys) /
                             ((float)sample_rate_hz * PIO_CYCLES_PER_SAMPLE));

    pio_gpio_init(m->pio, sck_pin);
    pio_gpio_init(m->pio, ws_pin);
    pio_gpio_init(m->pio, sd_pin);
    gpio_pull_down(sd_pin);           /* SD is tri-stated outside the mic's slot */
    pio_sm_set_consecutive_pindirs(m->pio, m->sm, sck_pin, 2, true);
    pio_sm_set_consecutive_pindirs(m->pio, m->sm, sd_pin, 1, false);

    pio_sm_init(m->pio, m->sm, offset, &c);
    pio_sm_set_enabled(m->pio, m->sm, true);
    /* The clock now runs continuously; the INMP441 needs ~85 ms to start. */
}

void mic_capture(const mic_t *m, int32_t *buf, size_t n) {
    /* drop old samples so the block is fresh audio */
    pio_sm_clear_fifos(m->pio, m->sm);
    for (size_t i = 0; i < n; i++) {
        uint32_t word = pio_sm_get_blocking(m->pio, m->sm);
        /* Bit 31 is the idle bit before the MSB (I2S one-bit delay),
         * bits 30..7 are the 24-bit sample. Shift left to drop the idle bit,
         * then arithmetic shift right to sign-extend to a 32-bit integer. */
        buf[i] = ((int32_t)(word << 1)) >> 8;
    }
}

mic_stats_t mic_analyse(const int32_t *buf, size_t n) {
    mic_stats_t st = {0};
    if (n == 0) return st;

    int64_t sum = 0;
    int32_t lo = INT32_MAX, hi = INT32_MIN;
    for (size_t i = 0; i < n; i++) {
        sum += buf[i];
        if (buf[i] < lo) lo = buf[i];
        if (buf[i] > hi) hi = buf[i];
    }
    st.dc_offset = (float)sum / (float)n;
    st.peak_to_peak = hi - lo;

    float acc = 0.0f;
    for (size_t i = 0; i < n; i++) {
        float d = (float)buf[i] - st.dc_offset;
        acc += d * d;
    }
    st.rms = sqrtf(acc / (float)n);
    return st;
}

uint8_t mic_level_percent(const mic_stats_t *st, float quiet_rms, float full_scale_rms) {
    if (quiet_rms <= 0.0f || full_scale_rms <= quiet_rms || st->rms <= quiet_rms) return 0;
    /* Loudness in decibels above the quiet level, scaled so that
     * quiet_rms -> 0 % and full_scale_rms -> 100 %. A log scale matches
     * how we hear: talking lands mid-scale, a clap near the top. */
    float db     = 20.0f * log10f(st->rms / quiet_rms);
    float db_max = 20.0f * log10f(full_scale_rms / quiet_rms);
    float pct = db * 100.0f / db_max;
    if (pct > 100.0f) pct = 100.0f;
    return (uint8_t)(pct + 0.5f);
}
