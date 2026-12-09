/*
 * wav.h - Turn INMP441 microphone samples into a standard .wav file in memory.
 *
 * The laptop's AI program downloads the voice clip as a WAV file
 * (16-bit, mono). The file = a 44-byte header followed by the samples.
 * Pure C (no hardware), unit-tested on the PC (tests/host/test_wav.c).
 */
#ifndef WAV_H
#define WAV_H

#include <stdint.h>

#define WAV_HEADER_BYTES 44

/* Write the 44-byte header of a mono, 16-bit PCM WAV file. */
void wav_write_header(uint8_t out[WAV_HEADER_BYTES], uint32_t sample_rate, uint32_t num_samples);

/* Convert one 32-bit word from the microphone's PIO FIFO into a 16-bit sample.
 * The 24-bit sample sits in bits 30..7 (see drivers/mic_i2s.pio); it is shifted
 * right by MIC_PCM_SHIFT (config.h, the digital volume) and clipped to int16. */
int16_t wav_pcm16_from_i2s(uint32_t fifo_word);

#endif /* WAV_H */
