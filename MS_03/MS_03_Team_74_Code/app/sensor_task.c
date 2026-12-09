/*
 * sensor_task.c - Force Feedback Monitor (Project Description subsystem 3).
 *
 * Owns the FSR. Every 20 ms it reads and filters the grip force and puts the
 * newest value into g_force_mailbox. Runs in parallel with the gripper so the
 * force is measured WHILE the servo moves.
 *
 * Priority 3, period 20 ms (50 Hz): fast enough for a smooth meter and for the
 * HOLD check, slow enough to cost almost no CPU.
 */
#include "FreeRTOS.h"
#include "task.h"
#include "app_ipc.h"
#include "config.h"
#include "fsr.h"

#define SENSOR_PERIOD_MS 20

void sensor_task(void *arg) {
    (void)arg;
    fsr_t fsr;
    fsr_init(&fsr, PIN_FSR, FSR_FILTER_ALPHA);
    fsr_set_calibration(&fsr, FSR_RAW_ZERO, FSR_RAW_FULL, FSR_UNITS_MAX);

    TickType_t last = xTaskGetTickCount();
    for (;;) {
        uint16_t units = fsr_read_units(&fsr);
        xQueueOverwrite(g_force_mailbox, &units);     /* readers always see the newest */
        vTaskDelayUntil(&last, pdMS_TO_TICKS(SENSOR_PERIOD_MS));
    }
}
