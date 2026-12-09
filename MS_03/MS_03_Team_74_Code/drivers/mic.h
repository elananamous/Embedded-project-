/*
 * mic.h - INMP441 digital I2S microphone driver.
 *
 * The INMP441 outputs 24-bit audio samples over I2S. The RP2040 has no I2S
 * peripheral, so one PIO state machine (see mic_i2s.pio) acts as the I2S
 * master: it generates SCK and WS and shifts in the SD data line.
 *
 * Wiring: SCK -> any GPIO, WS -> the NEXT GPIO (SCK + 1), SD -> any GPIO,
 *         VDD -> 3V3, GND -> GND, L/R -> GND (left channel).
 *
 * Captured blocks are kept as raw samples for the speech/keyword recognition
 * in Milestone 3; for Milestone 2 we compute the loudness of each block.
 */
#ifndef MIC_H
#define MIC_H

#include <stddef.h>
#include <stdint.h>
#include "pico/types.h"
#include "hardware/pio.h"

/* Called from the DMA interrupt when one of the two buffers is full:
 * which = 0 (ping) or 1 (pong). Keep it short: just wake a task. */
typedef void (*mic_dma_isr_cb_t)(int which, void *ctx);

typedef struct {
    PIO      pio;
    uint     sm;
    uint     sck_pin, ws_pin, sd_pin;
    uint32_t sample_rate_hz;
    /* DMA recording (mic_dma_start / mic_dma_stop) */
    int              dma_ch[2];      /* ping, pong channel (-1 = not claimed) */
    uint32_t        *dma_buf[2];
    size_t           dma_words;
    mic_dma_isr_cb_t dma_cb;
    void            *dma_ctx;
} mic_t;

typedef struct {
    float   dc_offset;        /* average value of the block (close to 0)        */
    float   rms;              /* loudness: RMS of the signal around the offset  */
    int32_t peak_to_peak;     /* max - min within the block                     */
} mic_stats_t;

/* ws_pin must be sck_pin + 1. sample_rate_hz: 8000..48000 (16000 is typical). */
void        mic_init(mic_t *m, uint sck_pin, uint ws_pin, uint sd_pin, uint32_t sample_rate_hz);

/* Blocking: fills buf with n signed 24-bit samples (takes n / sample_rate s). */
void        mic_capture(const mic_t *m, int32_t *buf, size_t n);

/* Non-blocking recording with DMA ("ping-pong"): two DMA channels copy the
 * microphone's FIFO words into `ping` and `pong` (block_words each), taking
 * turns, while the CPU is free. Each time a buffer is full, `cb` is called
 * from the interrupt; the caller must read that buffer (with
 * wav_pcm16_from_i2s) before the other one fills up. */
void        mic_dma_start(mic_t *m, uint32_t *ping, uint32_t *pong, size_t block_words,
                          mic_dma_isr_cb_t cb, void *ctx);
void        mic_dma_stop(mic_t *m);

/* Statistics of a captured block. */
mic_stats_t mic_analyse(const int32_t *buf, size_t n);

/* Map RMS to 0..100 % on a decibel scale:
 * quiet_rms (room noise) -> 0 %, full_scale_rms (loud clap) -> 100 %. */
uint8_t     mic_level_percent(const mic_stats_t *st, float quiet_rms, float full_scale_rms);

#endif /* MIC_H */
