/*
 * app_ipc.c - Queues, event group and the mutex-protected status (see app_ipc.h).
 */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"
#include "app_ipc.h"

QueueHandle_t      g_event_queue;
QueueHandle_t      g_force_mailbox;
QueueHandle_t      g_actuator_queue;
EventGroupHandle_t g_audio_events;

static SemaphoreHandle_t status_mutex;   /* protects `status`          */
static SemaphoreHandle_t print_mutex;    /* protects the serial output */
static app_status_t      status;

void app_ipc_init(void) {
    g_event_queue    = xQueueCreate(16, sizeof(app_event_t));
    g_force_mailbox  = xQueueCreate(1, sizeof(uint16_t));
    g_actuator_queue = xQueueCreate(8, sizeof(act_cmd_t));
    g_audio_events   = xEventGroupCreate();
    status_mutex     = xSemaphoreCreateMutex();
    print_mutex      = xSemaphoreCreateMutex();
    if (!(g_event_queue && g_force_mailbox && g_actuator_queue &&
          g_audio_events && status_mutex && print_mutex))
        panic("app_ipc_init: out of FreeRTOS heap");
    memset(&status, 0, sizeof status);
    status.servo_deg = 0.0f;
}

bool app_post_event(const app_event_t *ev) {
    return xQueueSend(g_event_queue, ev, 0) == pdTRUE;   /* 0 = never wait */
}

void app_status_get(app_status_t *out) {
    xSemaphoreTake(status_mutex, portMAX_DELAY);
    *out = status;
    xSemaphoreGive(status_mutex);
}

void app_status_set_game(game_state_t state, game_msg_t msg, led_mode_t led, uint16_t units,
                         uint32_t hold_left_ms, bool ai_online, const char *heard) {
    xSemaphoreTake(status_mutex, portMAX_DELAY);
    status.state = state;
    status.msg = msg;
    status.led = led;
    status.units = units;
    status.hold_left_ms = hold_left_ms;
    status.ai_online = ai_online;
    strncpy(status.heard, heard, HEARD_MAX - 1);
    status.heard[HEARD_MAX - 1] = '\0';
    xSemaphoreGive(status_mutex);
}

void app_status_set_actuators(float servo_deg, motor_state_t motor) {
    xSemaphoreTake(status_mutex, portMAX_DELAY);
    status.servo_deg = servo_deg;
    status.motor = motor;
    xSemaphoreGive(status_mutex);
}

void app_status_note_ai_poll(uint32_t now_ms) {
    xSemaphoreTake(status_mutex, portMAX_DELAY);
    status.last_ai_poll_ms = now_ms;
    xSemaphoreGive(status_mutex);
}

void app_log(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    xSemaphoreTake(print_mutex, portMAX_DELAY);
    vprintf(fmt, ap);
    xSemaphoreGive(print_mutex);
    va_end(ap);
}

uint32_t app_now_ms(void) {
    return to_ms_since_boot(get_absolute_time());
}
