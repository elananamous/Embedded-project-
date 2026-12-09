/*
 * display_task.c - User feedback on the 16x2 LCD and the USB serial log.
 *
 * Owns the LCD (no other task uses it, so it needs no mutex). Every 200 ms it
 * copies the status snapshot and shows the stage of the game. On every state
 * change it re-initialises the LCD first: motor current spikes can make the
 * LCD lose one 4-bit half of a byte, which turns the text into garbage; the
 * init sequence brings it back in sync (MS2 finding).
 *
 * Priority 1 (lowest), period 200 ms: purely cosmetic, may be delayed by
 * anything more important without harm.
 */
#include <stdio.h>
#include "FreeRTOS.h"
#include "task.h"
#include "app_ipc.h"
#include "config.h"
#include "lcd1602.h"

#define DISPLAY_PERIOD_MS 200
#define LOG_EVERY         5          /* serial status line every 5 x 200 ms = 1 s */
#define LCD_RESYNC_EVERY  15         /* LCD re-initialised every 15 x 200 ms = 3 s */

static lcd1602_t lcd;

static void lcd_start(void) {
    lcd_init(&lcd, LCD_I2C_PORT, PIN_LCD_SDA, PIN_LCD_SCL, LCD_I2C_ADDR);
}

/* Line 1 = what the player should do, line 2 = live values. */
static void show(const app_status_t *s) {
    char l1[LCD_COLS + 1], l2[LCD_COLS + 1];
    switch (s->state) {
    case GS_LOCKED:
        snprintf(l1, sizeof l1, "%s", s->msg == MSG_WRONG ? "Wrong answer!" :
                 s->msg == MSG_UNCLEAR ? "Didn't catch it" :
                 s->msg == MSG_AI_OFFLINE ? "AI offline" : "Solve the riddle");
        snprintf(l2, sizeof l2, "Press Speak");
        break;
    case GS_LISTENING:   snprintf(l1, sizeof l1, "Listening...");      snprintf(l2, sizeof l2, "Say the answer"); break;
    case GS_RECOGNISING: snprintf(l1, sizeof l1, "Thinking...");       snprintf(l2, sizeof l2, "AI on laptop");   break;
    case GS_WELCOME:     snprintf(l1, sizeof l1, "Unlocked!");         snprintf(l2, sizeof l2, "Press Start");    break;
    case GS_ADJUST:
        snprintf(l1, sizeof l1, "Adjust grip");
        snprintf(l2, sizeof l2, "F%3u/%3u S%3d", s->units, GRIP_TARGET_UNITS, (int)s->servo_deg);
        break;
    case GS_HOLD:
        snprintf(l1, sizeof l1, "HOLD %lu.%lus", (unsigned long)(s->hold_left_ms / 1000),
                 (unsigned long)(s->hold_left_ms % 1000 / 100));
        snprintf(l2, sizeof l2, "F%3u/%3u", s->units, GRIP_TARGET_UNITS);
        break;
    case GS_SUCCESS:     snprintf(l1, sizeof l1, "SUCCESS!");          snprintf(l2, sizeof l2, "Reward released"); break;
    case GS_FAIL:
        snprintf(l1, sizeof l1, "Grip lost!");
        snprintf(l2, sizeof l2, "%s", s->msg == MSG_TRY_AGAIN ? "TRY AGAIN" : "Releasing...");
        break;
    default:             snprintf(l1, sizeof l1, "?");                 l2[0] = '\0';                  break;
    }
    lcd_print_line(&lcd, 0, l1);
    lcd_print_line(&lcd, 1, l2);
}

void display_task(void *arg) {
    (void)arg;
    lcd_start();
    game_state_t shown = (game_state_t)-1;
    unsigned n = 0;

    TickType_t last = xTaskGetTickCount();
    for (;;) {
        app_status_t s;
        app_status_get(&s);
        /* Resync the LCD on every new stage AND every 3 s: servo/motor current
         * spikes can make it lose a 4-bit half of a byte (garbage text); the
         * init sequence always brings it back in sync. */
        if (s.state != shown || n % LCD_RESYNC_EVERY == 0) {
            lcd_start();
            shown = s.state;
        }
        show(&s);

        if (++n % LOG_EVERY == 0) {
            app_log("[STATUS] %-11s force %3u servo %5.1f motor %d led %d ai %s heard \"%s\"\n",
                    game_state_name(s.state), s.units, s.servo_deg, s.motor, s.led,
                    s.ai_online ? "online" : "offline", s.heard);
        }
        vTaskDelayUntil(&last, pdMS_TO_TICKS(DISPLAY_PERIOD_MS));
    }
}
