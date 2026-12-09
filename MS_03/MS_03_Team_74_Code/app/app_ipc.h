/*
 * app_ipc.h - How the FreeRTOS tasks talk to each other.
 *
 * No task reads or writes another task's variables directly. Instead:
 *
 *   g_event_queue    web page / serial / audio  ->  control_task
 *                    ("Speak pressed", "arrow held", "clip recorded", "AI said...")
 *   g_force_mailbox  sensor_task  ->  control_task  (latest FSR reading; a 1-item
 *                    queue that is overwritten, so readers always get the newest)
 *   g_actuator_queue control_task ->  actuator_task ("move servo", "release reward"...)
 *   g_audio_events   event group between control_task, audio_task and the web
 *                    server (record request, clip ready, clip taken)
 *   status snapshot  everything the web page and LCD show; written and read
 *                    only through app_status_*() under a mutex
 *   app_log()        printf protected by a mutex, so lines from two tasks
 *                    never mix
 */
#ifndef APP_IPC_H
#define APP_IPC_H

#include <stdbool.h>
#include <stdint.h>
#include "FreeRTOS.h"
#include "queue.h"
#include "event_groups.h"
#include "game_logic.h"

/* ---------- events into control_task ---------- */
typedef enum {
    EV_SPEAK,          /* Speak button                               */
    EV_START,          /* Start button                               */
    EV_PLAY_AGAIN,     /* PLAY AGAIN button                          */
    EV_RESET,          /* reset (serial key 'r'; the GP14 button is read by control_task) */
    EV_ARROW,          /* arrow = -1 open, +1 close, 0 released      */
    EV_CLIP_RECORDED,  /* audio_task finished a recording            */
    EV_AI_RESULT       /* verdict from the laptop: ai + heard        */
} app_event_type_t;

#define HEARD_MAX 24
typedef struct {
    app_event_type_t type;
    int8_t           arrow;
    ai_result_t      ai;
    char             heard[HEARD_MAX];
} app_event_t;

/* ---------- commands into actuator_task ---------- */
typedef enum { CMD_SERVO_DIR, CMD_SERVO_OPEN, CMD_MOTOR_RELEASE, CMD_MOTOR_FAIL,
               CMD_MOTOR_STOP, CMD_LED } act_cmd_type_t;
typedef struct {
    act_cmd_type_t type;
    int8_t         dir;      /* CMD_SERVO_DIR */
    led_mode_t     led;      /* CMD_LED       */
} act_cmd_t;

/* ---------- shared status (web page + LCD) ---------- */
typedef enum { MOTOR_STATE_STOPPED, MOTOR_STATE_RELEASE, MOTOR_STATE_FAIL } motor_state_t;
typedef struct {
    /* written by control_task */
    game_state_t  state;
    game_msg_t    msg;
    led_mode_t    led;
    uint16_t      units;
    uint32_t      hold_left_ms;
    bool          ai_online;
    char          heard[HEARD_MAX];
    /* written by actuator_task */
    float         servo_deg;
    motor_state_t motor;
    /* written by the web server */
    uint32_t      last_ai_poll_ms;   /* when riddle_ai.py last asked for a clip */
} app_status_t;

/* ---------- audio event-group bits ---------- */
#define AUDIO_REC_REQ     (1u << 0)   /* control -> audio: record a clip            */
#define AUDIO_CLIP_READY  (1u << 1)   /* audio -> web: a new clip can be downloaded */
#define AUDIO_CLIP_TAKEN  (1u << 2)   /* web -> audio: the laptop fetched the clip  */

extern QueueHandle_t      g_event_queue;      /* 16 x app_event_t */
extern QueueHandle_t      g_force_mailbox;    /*  1 x uint16_t    */
extern QueueHandle_t      g_actuator_queue;   /*  8 x act_cmd_t   */
extern EventGroupHandle_t g_audio_events;

void app_ipc_init(void);                       /* create everything above (before the scheduler) */
bool app_post_event(const app_event_t *ev);    /* never blocks; false if the queue is full */

void app_status_get(app_status_t *out);        /* copy of the whole snapshot */
void app_status_set_game(game_state_t state, game_msg_t msg, led_mode_t led, uint16_t units,
                         uint32_t hold_left_ms, bool ai_online, const char *heard);
void app_status_set_actuators(float servo_deg, motor_state_t motor);
void app_status_note_ai_poll(uint32_t now_ms);

void app_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
uint32_t app_now_ms(void);

/* ---------- the tasks (each in its own file) ---------- */
void control_task(void *arg);
void sensor_task(void *arg);
void actuator_task(void *arg);
void display_task(void *arg);
void audio_task(void *arg);

/* The recorded clip as a complete .wav file (valid while AUDIO_CLIP_READY). */
#include <stddef.h>
const uint8_t *audio_clip_data(void);
size_t         audio_clip_bytes(void);

#endif /* APP_IPC_H */
