/*
 * wav.c - WAV header and INMP441 sample conversion (see wav.h).
 */
#include "wav.h"
#include "config.h"

/* WAV numbers are little-endian: lowest byte first. */
static void put_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static void put_u16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put_tag(uint8_t *p, const char *tag) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)tag[i]; }

void wav_write_header(uint8_t h[WAV_HEADER_BYTES], uint32_t sample_rate, uint32_t num_samples) {
    const uint16_t channels = 1, bits = 16, block_align = channels * bits / 8;
    const uint32_t data_bytes = num_samples * block_align;

    put_tag(h + 0, "RIFF"); put_u32(h + 4, 36 + data_bytes); put_tag(h + 8, "WAVE");
    put_tag(h + 12, "fmt ");                     /* format chunk, 16 bytes long   */
    put_u32(h + 16, 16);
    put_u16(h + 20, 1);                          /* 1 = uncompressed PCM          */
    put_u16(h + 22, channels);
    put_u32(h + 24, sample_rate);
    put_u32(h + 28, sample_rate * block_align);  /* bytes per second              */
    put_u16(h + 32, block_align);
    put_u16(h + 34, bits);
    put_tag(h + 36, "data"); put_u32(h + 40, data_bytes);
}

int16_t wav_pcm16_from_i2s(uint32_t word) {
    /* << 1 drops the I2S delay bit; >> 8 as a SIGNED int keeps the 24 data
     * bits and copies the sign bit, so negative samples stay negative. */
    int32_t s24 = ((int32_t)(word << 1)) >> 8;
    int32_t s = s24 >> MIC_PCM_SHIFT;
    if (s > 32767)  s = 32767;                   /* clip instead of wrapping around */
    if (s < -32768) s = -32768;
    return (int16_t)s;
}
