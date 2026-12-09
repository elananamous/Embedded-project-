/*
 * web_server.h - "Engraved Control Tablet" web interface driver (Pico W only).
 *
 * The Pico W creates its own Wi-Fi network (access point). A phone or laptop
 * joins it and opens http://192.168.4.1 to get the control page:
 *
 *   Locked screen  : shows the riddle; unlocks when the spoken answer is right
 *   Welcome screen : Start button
 *   Control screen : live Grip Integrity Meter + Close/Open arrows (hold to move)
 *
 * This driver is the web equivalent of a sensor + display:
 *   INPUTS  (from the browser) : web_get_arrow(), web_take_start()
 *   OUTPUTS (to the browser)   : web_publish() - what the page shows
 *
 * HTTP endpoints:
 *   GET /             the page itself
 *   GET /status       JSON with the published status (polled every 200 ms)
 *   GET /cmd?a=close  arrow held: close   (repeated every 120 ms while held)
 *   GET /cmd?a=open   arrow held: open
 *   GET /cmd?a=stop   arrow released
 *   GET /cmd?a=start  Start / Play again pressed
 *
 * Safety: an arrow counts as held only while commands keep arriving. If the
 * phone disconnects mid-press, the arrow releases itself after the timeout.
 */
#ifndef WEB_SERVER_H
#define WEB_SERVER_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    WEB_SCREEN_LOCKED = 0,   /* riddle shown, controls hidden          */
    WEB_SCREEN_WELCOME,      /* unlocked, Start button                  */
    WEB_SCREEN_ADJUST,       /* RGB red, arrows active                  */
    WEB_SCREEN_HOLD,         /* RGB blue, 5 s countdown                 */
    WEB_SCREEN_SUCCESS,      /* RGB green, reward released              */
    WEB_SCREEN_FAIL          /* RGB red/yellow flash, "TRY AGAIN"       */
} web_screen_t;

typedef enum {
    WEB_ARROW_NONE = 0,
    WEB_ARROW_CLOSE,
    WEB_ARROW_OPEN
} web_arrow_t;

/* Everything the page displays. Fill it in and pass it to web_publish(). */
typedef struct {
    web_screen_t screen;
    bool         wrong_answer;   /* locked screen: show "wrong answer"       */
    bool         try_again;      /* welcome screen: show "TRY AGAIN"         */
    uint16_t     units;          /* live FSR reading (grip meter)            */
    uint16_t     target;         /* target zone centre                       */
    uint16_t     tolerance;      /* target zone half-width                   */
    uint16_t     units_max;      /* meter full scale                         */
    float        servo_deg;      /* current gripper angle                    */
    uint32_t     hold_left_ms;   /* hold-mode countdown                      */
} web_status_t;

/* Start Wi-Fi (access point), the DHCP server and the HTTP server.
 * password must be at least 8 characters (WPA2).
 * riddle must not contain double quotes or backslashes (it is sent as JSON).
 * Returns false if the Wi-Fi chip could not be started. */
bool web_init(const char *ssid, const char *password, const char *riddle,
              uint32_t arrow_timeout_ms);

/* Update what /status reports. Cheap; call it every few tens of ms. */
void web_publish(const web_status_t *st);

/* Arrow currently held in the browser (NONE once the timeout has passed). */
web_arrow_t web_get_arrow(uint32_t now_ms);

/* True once for every press of Start / Play again. */
bool web_take_start(void);

/* "192.168.4.1" - for printing instructions. */
const char *web_ip(void);

/* Number of HTTP requests served so far (handy for debugging). */
uint32_t web_request_count(void);

const char *web_screen_name(web_screen_t s);
const char *web_arrow_name(web_arrow_t a);

#endif /* WEB_SERVER_H */
