/*
 * test_wav.c - PC unit tests for app/wav.c (WAV header + INMP441 sample conversion).
 */
#include "test_runner.h"
#include "wav.h"
#include "config.h"

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

/* Build the 32-bit FIFO word the PIO program pushes for a 24-bit sample:
 * bit 31 = idle bit before the MSB (I2S one-bit delay), bits 30..7 = sample. */
static uint32_t fifo_word(int32_t sample24) { return ((uint32_t)sample24 & 0xFFFFFFu) << 7; }

TEST(test_header_magic) {
    uint8_t h[WAV_HEADER_BYTES];
    wav_write_header(h, 16000, 40000);
    CHECK(h[0] == 'R' && h[1] == 'I' && h[2] == 'F' && h[3] == 'F');
    CHECK(h[8] == 'W' && h[9] == 'A' && h[10] == 'V' && h[11] == 'E');
    CHECK(h[36] == 'd' && h[37] == 'a' && h[38] == 't' && h[39] == 'a');
}

TEST(test_header_sizes) {
    uint8_t h[WAV_HEADER_BYTES];
    wav_write_header(h, 16000, 40000);
    CHECK_EQ(le32(h + 4), 80036);      /* RIFF size = 36 + data bytes */
    CHECK_EQ(le32(h + 40), 80000);     /* data bytes = 2 * samples    */
    CHECK_EQ(le32(h + 24), 16000);     /* sample rate                 */
    CHECK_EQ(le32(h + 28), 32000);     /* byte rate                   */
    CHECK_EQ(le16(h + 22), 1);         /* mono                        */
    CHECK_EQ(le16(h + 34), 16);        /* bits per sample             */
}

TEST(test_pcm_positive) {
    CHECK_EQ(wav_pcm16_from_i2s(fifo_word(0x001000)), 0x1000 >> MIC_PCM_SHIFT);
}

TEST(test_pcm_negative) {
    CHECK_EQ(wav_pcm16_from_i2s(fifo_word(-4096)), -4096 >> MIC_PCM_SHIFT);
}

TEST(test_pcm_saturates) {
    CHECK_EQ(wav_pcm16_from_i2s(fifo_word(0x7FFFFF)), 32767);
    CHECK_EQ(wav_pcm16_from_i2s(fifo_word(-0x800000)), -32768);
}

int main(void) {
    RUN(test_header_magic);
    RUN(test_header_sizes);
    RUN(test_pcm_positive);
    RUN(test_pcm_negative);
    RUN(test_pcm_saturates);
    return test_summary();
}
