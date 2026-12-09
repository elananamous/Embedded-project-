/*
 * web_server.h - "Engraved Control Tablet": Wi-Fi access point + HTTP server.
 *
 * The Pico W creates its own Wi-Fi network (WIFI_SSID / WIFI_PASSWORD in
 * config.h). A phone or the laptop joins it and opens http://192.168.4.1.
 *
 * HTTP endpoints:
 *   GET /                    the control page (net/web_page.html)
 *   GET /status              JSON snapshot of the station (polled every 200 ms)
 *   GET /cmd?a=<action>      speak | start | again | close | open | stop
 *                            (close/open repeat every 120 ms while held)
 *   GET /ai/clip             for riddle_ai.py: the newest voice clip as a .wav
 *                            file (200), or 204 No Content if there is none
 *   GET /ai/result?r=<v>&text=<heard>
 *                            riddle_ai.py's verdict: v = correct | wrong | unclear
 *
 * The server never runs game logic: every request becomes an app_event_t for
 * control_task, and every answer is built from the mutex-protected status.
 * lwIP calls our callbacks from its own FreeRTOS task (tcpip thread).
 */
#ifndef WEB_SERVER_H
#define WEB_SERVER_H

#include <stdbool.h>
#include <stdint.h>

/* Start Wi-Fi (access point), DHCP and HTTP. Call from a FreeRTOS task.
 * password: at least 8 characters (WPA2). riddle: no quotes or backslashes.
 * Returns false if the Wi-Fi chip could not be started. */
bool web_init(const char *ssid, const char *password, const char *riddle);

/* "192.168.4.1" - for printing instructions. */
const char *web_ip(void);

/* FreeRTOS task that calls web_init() once and then deletes itself. */
void network_task(void *arg);

#endif /* WEB_SERVER_H */
