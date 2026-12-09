/*
 * audio_task.c - Network Activation, part 1: record the spoken riddle answer.
 *
 * Owns the INMP441 microphone. It sleeps until control_task sets
 * AUDIO_REC_REQ (Speak pressed), then records CLIP_SAMPLES (2.5 s):
 *   - two DMA channels copy the microphone's FIFO into two small buffers,
 *     taking turns ("ping-pong"), so the CPU is free while audio streams in;
 *   - the DMA interrupt only wakes this task (task notification) - it does no
 *     work itself;
 *   - this task converts each full buffer to 16-bit samples in the clip.
 * When the clip is complete it writes the WAV header, sets AUDIO_CLIP_READY
 * (the web server may now hand it to the laptop) and tells control_task.
 *
 * Priority 2, no period (blocks until asked): recording is a burst job; it
 * must keep up with the DMA (one buffer every 16 ms) but must never delay the
 * control loop.
 */
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "app_ipc.h"
#include "config.h"
#include "mic.h"
#include "wav.h"

#define BLOCK_WORDS 256                  /* 256 samples = 16 ms at 16 kHz */

static mic_t    mic;
static uint32_t ping[BLOCK_WORDS], pong[BLOCK_WORDS];
static uint8_t  clip[WAV_HEADER_BYTES + 2 * CLIP_SAMPLES];   /* the .wav file */
static TaskHandle_t self;

/* DMA interrupt: buffer `which` (0 = ping, 1 = pong) is full. Just wake the task. */
static void on_block(int which, void *ctx) {
    (void)ctx;
    BaseType_t woken = pdFALSE;
    xTaskNotifyFromISR(self, 1u << which, eSetBits, &woken);
    portYIELD_FROM_ISR(woken);
}

/* Record one clip. Returns the number of samples captured. */
static uint32_t record_clip(void) {
    int16_t *samples = (int16_t *)(clip + WAV_HEADER_BYTES);
    uint32_t n = 0, pending = 0;
    int expected = 0;                    /* buffers fill in turn: ping, pong, ping... */

    xTaskNotifyStateClear(NULL);
    mic_dma_start(&mic, ping, pong, BLOCK_WORDS, on_block, NULL);
    while (n < CLIP_SAMPLES) {
        uint32_t bits;
        if (xTaskNotifyWait(0, UINT32_MAX, &bits, pdMS_TO_TICKS(200)) == pdFALSE) {
            app_log("[AUDIO] no data from the microphone - check SCK/WS/SD wiring\n");
            break;
        }
        pending |= bits;
        while (n < CLIP_SAMPLES && (pending & (1u << expected))) {
            const uint32_t *buf = expected ? pong : ping;
            for (int i = 0; i < BLOCK_WORDS && n < CLIP_SAMPLES; i++)
                samples[n++] = wav_pcm16_from_i2s(buf[i]);
            pending &= ~(1u << expected);
            expected ^= 1;
        }
    }
    mic_dma_stop(&mic);
    return n;
}

void audio_task(void *arg) {
    (void)arg;
    self = xTaskGetCurrentTaskHandle();
    mic_init(&mic, PIN_MIC_SCK, PIN_MIC_WS, PIN_MIC_SD, MIC_SAMPLE_RATE_HZ);

    for (;;) {
        /* sleep until Speak (clears the request bit when it wakes) */
        xEventGroupWaitBits(g_audio_events, AUDIO_REC_REQ, pdTRUE, pdFALSE, portMAX_DELAY);
        xEventGroupClearBits(g_audio_events, AUDIO_CLIP_READY | AUDIO_CLIP_TAKEN);
        app_log("[AUDIO] recording %u ms...\n", (unsigned)(CLIP_SAMPLES * 1000u / MIC_SAMPLE_RATE_HZ));

        uint32_t n = record_clip();
        if (n < CLIP_SAMPLES) continue;  /* control_task times out -> "didn't catch that" */

        wav_write_header(clip, MIC_SAMPLE_RATE_HZ, CLIP_SAMPLES);
        xEventGroupSetBits(g_audio_events, AUDIO_CLIP_READY);
        app_event_t ev = { .type = EV_CLIP_RECORDED };
        app_post_event(&ev);
        app_log("[AUDIO] clip ready (%u bytes)\n", (unsigned)sizeof clip);
    }
}

const uint8_t *audio_clip_data(void) { return clip; }
size_t         audio_clip_bytes(void) { return sizeof clip; }
