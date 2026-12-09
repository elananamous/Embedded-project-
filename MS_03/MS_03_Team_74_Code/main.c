/*
 * CSEN701 - Embedded Systems Architecture - Milestone 3 - Team 74
 * Project 1: "The Neural Calibrator" - complete station on FreeRTOS.
 *
 * main() only creates the communication objects and the tasks, then hands
 * the CPU to the FreeRTOS scheduler. Each task owns its hardware:
 *
 *   task        prio  period     stack   owns / job
 *   control       4   20 ms      1024   game statechart (supervisor)
 *   sensor        3   20 ms       512   FSR -> force mailbox
 *   actuator      3   10 ms       512   servo, DC motor, RGB LED
 *   audio         2   on request 1024   INMP441 recording (DMA)
 *   network       2   once       1024   Wi-Fi access point + web server
 *   display       1   200 ms      768   LCD + serial status
 *   (lwIP tcpip task, prio 5, and the FreeRTOS timer task are started by the SDK)
 *
 * Stacks are in 32-bit words. Pins, timings and calibration: config.h.
 */
#include <stdio.h>
#include "pico/stdlib.h"
#include "FreeRTOS.h"
#include "task.h"
#include "app_ipc.h"
#if NC_HAS_WIFI
#include "web_server.h"
#endif

#define PRIO_CONTROL   4
#define PRIO_SENSOR    3
#define PRIO_ACTUATOR  3
#define PRIO_AUDIO     2
#define PRIO_NETWORK   2
#define PRIO_DISPLAY   1

static void create(TaskFunction_t fn, const char *name, uint32_t stack_words, UBaseType_t prio) {
    if (xTaskCreate(fn, name, stack_words, NULL, prio, NULL) != pdPASS)
        panic("could not create task %s (out of FreeRTOS heap)", name);
}

int main(void) {
    stdio_init_all();
    app_ipc_init();

    create(control_task,  "control",  1024, PRIO_CONTROL);
    create(sensor_task,   "sensor",    512, PRIO_SENSOR);
    create(actuator_task, "actuator",  512, PRIO_ACTUATOR);
    create(audio_task,    "audio",    1024, PRIO_AUDIO);
#if NC_HAS_WIFI
    create(network_task,  "network",  1024, PRIO_NETWORK);
#endif
    create(display_task,  "display",   768, PRIO_DISPLAY);

    vTaskStartScheduler();          /* never returns */
    for (;;) { }
}

/* FreeRTOS hooks enabled in FreeRTOSConfig.h: stop loudly instead of misbehaving. */
void vApplicationMallocFailedHook(void) { panic("FreeRTOS: out of heap"); }
void vApplicationStackOverflowHook(TaskHandle_t task, char *name) {
    (void)task;
    panic("FreeRTOS: stack overflow in task %s", name);
}
