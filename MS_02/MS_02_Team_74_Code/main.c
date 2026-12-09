/*
 * CSEN701 - Embedded Systems Architecture - Milestone 2 - Team 74
 * Project 1: "The Neural Calibrator" - sensor & actuator driver test harness
 *
 * Each driver is exercised in its own test mode. Switch modes with the
 * mode button (GP14) or from a USB serial monitor:
 *     n      -> next mode
 *     1..7   -> jump to a mode
 *     h      -> print help
 *
 *   Mode 1  SERVO      : gripper servo sweeps between its safe limits,
 *                        closing slowly and opening fast
 *   Mode 2  MOTOR      : reward motor releases one coin (half a turn) on entry;
 *                        serial keys: r release, g spin, s stop, +/- speed,
 *                        d reverse direction, [ ] release time
 *   Mode 3  RGB        : status colours Red -> Blue -> Green -> Red/Yellow flash
 *   Mode 4  FSR        : grip force controls LED brightness (blue)
 *   Mode 5  MIC        : sound level controls LED brightness (green)
 *   Mode 6  LCD        : 16x2 I2C LCD shows the live FSR units and mic level
 *   Mode 7  WEB GAME   : (Pico W only) the full game driven from the browser:
 *                        join Wi-Fi "NeuralCalibrator-74", open 192.168.4.1.
 *                        Locked riddle screen -> Welcome/Start -> arrows
 *                        move the gripper while the live meter shows the FSR.
 *                        Until voice recognition exists (MS3), the riddle is
 *                        answered from the serial monitor:
 *                          u = correct answer (unlock), x = wrong answer,
 *                          r = re-lock and start over
 *
 * Every hardware detail (pins, limits, calibration) is in config.h.
 */
#include <stdio.h>
#include <stdlib.h>
#include "pico/stdlib.h"

#include "config.h"
#include "button.h"
#include "servo.h"
#include "dc_motor.h"
#include "rgb_led.h"
#include "fsr.h"
#include "mic.h"
#include "lcd1602.h"

/* NC_HAS_WIFI is defined by CMakeLists.txt when building for a Pico W */
#ifndef NC_HAS_WIFI
#define NC_HAS_WIFI 0
#endif
#if NC_HAS_WIFI
#include "web_server.h"
#endif

/* ------------------------------------------------------------------ */
/* Devices                                                             */
/* ------------------------------------------------------------------ */
static button_t   mode_btn;
static servo_t    gripper;
static dc_motor_t reward_motor;
static rgb_led_t  status_led;
static fsr_t      grip_fsr;
static mic_t      mic;
static int32_t    mic_buf[MIC_BLOCK_SAMPLES];
static lcd1602_t  lcd;

/* Re-run the LCD start-up sequence. Motor/servo current spikes can make the
 * LCD miss one 4-bit half of a byte; after that every character is shifted
 * and the screen shows garbage. The HD44780 reset sequence in lcd_init()
 * brings it back in sync from any state (~60 ms). */
static void lcd_resync(void) {
    lcd_init(&lcd, LCD_I2C_PORT, PIN_LCD_SDA, PIN_LCD_SCL, LCD_I2C_ADDR);
}

/* ------------------------------------------------------------------ */
/* Test modes                                                          */
/* ------------------------------------------------------------------ */
typedef enum {
    MODE_SERVO = 0,
    MODE_MOTOR,
    MODE_RGB,
    MODE_FSR,
    MODE_MIC,
    MODE_LCD,
#if NC_HAS_WIFI
    MODE_WEB,
#endif
    MODE_COUNT
} test_mode_t;

static const char *const MODE_NAMES[MODE_COUNT] = {
    "SERVO sweep", "DC MOTOR CW/CCW", "RGB status colours",
    "FSR -> LED brightness", "MIC -> LED brightness", "LCD live readings",
#if NC_HAS_WIFI
    "WEB GAME (Wi-Fi control tablet)",
#endif
};

static test_mode_t mode;
static uint32_t    last_print_ms;

/* true once every PRINT_PERIOD_MS, so serial output stays readable */
static bool print_due(uint32_t now) {
    if ((now - last_print_ms) >= PRINT_PERIOD_MS) {
        last_print_ms = now;
        return true;
    }
    return false;
}

#if NC_HAS_WIFI
/* Signed difference that is safe with unsigned readings */
static int diff_units(uint16_t a, uint16_t b) {
    return (int)a - (int)b;
}
#endif

/* ---------------- Mode 1: servo sweep ---------------- */
#define SERVO_SWEEP_STEP_MS   15
#define SERVO_SWEEP_SLOW_DEG  1.0f   /* degrees per step: slow sweep */
#define SERVO_SWEEP_FAST_DEG  4.0f   /* degrees per step: fast sweep */

static float    sweep_dir;
static float    sweep_step_deg;      /* alternates slow / fast at each limit */
static uint32_t sweep_last_ms;

static void servo_test_enter(uint32_t now) {
    servo_set_angle(&gripper, gripper.lower_limit_deg);
    sweep_dir = 1.0f;
    sweep_step_deg = SERVO_SWEEP_SLOW_DEG;
    sweep_last_ms = now;
}

static void servo_test_tick(uint32_t now) {
    if ((now - sweep_last_ms) >= SERVO_SWEEP_STEP_MS) {
        sweep_last_ms = now;
        float a = servo_step(&gripper, sweep_dir * sweep_step_deg);
        bool at_upper = (sweep_dir > 0.0f) && (a >= gripper.upper_limit_deg);
        bool at_lower = (sweep_dir < 0.0f) && (a <= gripper.lower_limit_deg);
        if (at_upper || at_lower) {
            /* reverse direction and switch speed, so every sweep
             * varies angle, direction AND speed */
            sweep_dir = -sweep_dir;
            sweep_step_deg = (sweep_step_deg == SERVO_SWEEP_SLOW_DEG)
                               ? SERVO_SWEEP_FAST_DEG : SERVO_SWEEP_SLOW_DEG;
        }
    }
    if (print_due(now)) {
        printf("[SERVO] angle = %5.1f deg  dir = %-7s  speed = %s\n",
               servo_get_angle(&gripper),
               sweep_dir > 0.0f ? "closing" : "opening",
               sweep_step_deg == SERVO_SWEEP_SLOW_DEG ? "slow" : "fast");
    }
}

/* ---------------- Mode 2: DC motor ---------------- */
/* The motor starts STOPPED. Serial keys control it and vary its performance:
 *   g  spin continuously        s  stop (brake)
 *   +  faster (5 % steps)       -  slower
 *   d  reverse direction (CW <-> CCW)
 *   r  release ONE coin: turn half a revolution (timed) and brake
 *   ]  release turn longer (+5 ms)    [  shorter (-5 ms)                  */
#define MOTOR_TEST_STEP_PCT  5
#define MOTOR_RELEASE_STEP_MS 5

static int      motor_test_speed;    /* 0..100 % */
static bool     motor_test_ccw;
static bool     motor_test_running;
static uint32_t motor_release_ms;    /* tunable live with [ and ] */

/* Start turning in the current direction at speed_pct. Kick start: a short
 * full-power burst overcomes the gearbox's static friction, so the motor
 * can then keep turning at a much lower speed than it needs from rest. */
static void motor_test_spin(int speed_pct) {
    if (speed_pct <= 0) { motor_stop(&reward_motor); return; }
    if (motor_test_ccw) motor_ccw(&reward_motor, 100);
    else                motor_cw(&reward_motor, 100);
    sleep_ms(MOTOR_KICK_MS);
    if (motor_test_ccw) motor_ccw(&reward_motor, (uint8_t)speed_pct);
    else                motor_cw(&reward_motor, (uint8_t)speed_pct);
}

static void motor_test_brake(void) {
    motor_brake(&reward_motor);      /* both inputs high: fast stop */
    sleep_ms(200);
    motor_stop(&reward_motor);
    motor_test_running = false;
}

/* Reward chute: half a turn (one coin), timed because there is no encoder. */
static void motor_release_coin(void) {
    printf("[MOTOR] RELEASE: %s at %d %% for %lu ms, then brake\n",
           motor_test_ccw ? "CCW" : "CW", motor_test_speed,
           (unsigned long)motor_release_ms);
    motor_test_spin(motor_test_speed);
    sleep_ms(motor_release_ms > MOTOR_KICK_MS ? motor_release_ms - MOTOR_KICK_MS : 0);
    motor_test_brake();
    lcd_resync();                    /* the motor's spikes can garble the LCD */
}

/* Entering mode 2 (button or key) releases one coin automatically after
 * MOTOR_AUTO_DELAY_MS, so the demo works with the mode button alone. */
#define MOTOR_AUTO_DELAY_MS  1000
static uint32_t motor_enter_ms;
static bool     motor_auto_done;

static void motor_test_enter(uint32_t now) {
    motor_enter_ms  = now;
    motor_auto_done = false;
    motor_test_speed   = MOTOR_REWARD_SPEED_PCT;
    motor_test_ccw     = false;
    motor_test_running = false;
    motor_release_ms   = REWARD_MOTOR_TIME_MS;
    motor_stop(&reward_motor);
    printf("[MOTOR] stopped. Keys: g spin, s stop, +/- speed, d reverse, "
           "r release coin, [/] release time\n");
}

static void motor_test_key(int c) {
    switch (c) {
    case 'g': case 'G': motor_test_running = true;  break;
    case 's': case 'S': motor_test_brake(); printf("[MOTOR] stopped\n"); return;
    case '+': case '=': motor_test_speed += MOTOR_TEST_STEP_PCT; break;
    case '-':           motor_test_speed -= MOTOR_TEST_STEP_PCT; break;
    case 'd': case 'D':
        motor_stop(&reward_motor);       /* brief stop before reversing */
        sleep_ms(300);
        motor_test_ccw = !motor_test_ccw;
        break;
    case 'r': case 'R': motor_release_coin(); return;
    case ']': motor_release_ms += MOTOR_RELEASE_STEP_MS;
              printf("[MOTOR] release time = %lu ms\n", (unsigned long)motor_release_ms); return;
    case '[': if (motor_release_ms > MOTOR_RELEASE_STEP_MS) motor_release_ms -= MOTOR_RELEASE_STEP_MS;
              printf("[MOTOR] release time = %lu ms\n", (unsigned long)motor_release_ms); return;
    default: return;
    }
    if (motor_test_speed > 100) motor_test_speed = 100;
    if (motor_test_speed < 0)   motor_test_speed = 0;
    printf("[MOTOR] %s, %s at %d %%\n", motor_test_running ? "spinning" : "stopped (g to spin)",
           motor_test_ccw ? "CCW" : "CW", motor_test_speed);
    if (motor_test_running) motor_test_spin(motor_test_speed);
}

static void motor_test_tick(uint32_t now) {
    if (!motor_auto_done && (now - motor_enter_ms) >= MOTOR_AUTO_DELAY_MS) {
        motor_auto_done = true;
        lcd_print_line(&lcd, 1, "Releasing coin");
        motor_release_coin();
        lcd_print_line(&lcd, 1, "Coin released");
    }
    if (motor_test_running && print_due(now)) {
        printf("[MOTOR] dir = %-5s speed = %3u %%\n",
               motor_dir_name(motor_get_dir(&reward_motor)),
               motor_get_speed(&reward_motor));
    }
}

/* ---------------- Mode 3: RGB status colours ---------------- */
#define RGB_STEP_MS  2000

static int      rgb_step;
static uint32_t rgb_step_start;

static void rgb_show_step(int step) {
    switch (step) {
        case 0: rgb_set(&status_led, RGB_RED);   printf("[RGB] RED   (Adjustment mode)\n"); break;
        case 1: rgb_set(&status_led, RGB_BLUE);  printf("[RGB] BLUE  (Hold mode)\n");       break;
        case 2: rgb_set(&status_led, RGB_GREEN); printf("[RGB] GREEN (Success)\n");         break;
        default:
            rgb_flash(&status_led, RGB_RED, RGB_YELLOW, 200);
            printf("[RGB] RED/YELLOW flash (Error cue)\n");
            break;
    }
}

static void rgb_test_enter(uint32_t now) {
    rgb_step = 0;
    rgb_step_start = now;
    rgb_show_step(rgb_step);
}

static void rgb_test_tick(uint32_t now) {
    if ((now - rgb_step_start) >= RGB_STEP_MS) {
        rgb_step = (rgb_step + 1) % 4;
        rgb_step_start = now;
        rgb_show_step(rgb_step);
    }
}

/* ---------------- Mode 4: FSR -> LED brightness ---------------- */
static void fsr_test_enter(uint32_t now) {
    (void)now;
    rgb_off(&status_led);
}

static void fsr_test_tick(uint32_t now) {
    float    filtered = fsr_update(&grip_fsr);
    uint16_t units    = fsr_to_units(&grip_fsr, filtered);
    uint8_t  bright   = (uint8_t)((uint32_t)units * 255u / FSR_UNITS_MAX);
    rgb_set_rgb(&status_led, 0, 0, bright);

    if (print_due(now)) {
        printf("[FSR] raw = %4u  filtered = %7.1f  units = %3u / %u  LED = %3u\n",
               fsr_read_raw(&grip_fsr), filtered, units, FSR_UNITS_MAX, bright);
    }
}

/* ---------------- Mode 5: MIC -> LED brightness ---------------- */
static void mic_test_enter(uint32_t now) {
    (void)now;
    rgb_off(&status_led);
}

static void mic_test_tick(uint32_t now) {
    mic_capture(&mic, mic_buf, MIC_BLOCK_SAMPLES);   /* ~32 ms */
    mic_stats_t st = mic_analyse(mic_buf, MIC_BLOCK_SAMPLES);
    uint8_t level  = mic_level_percent(&st, MIC_RMS_QUIET, MIC_RMS_FULL_SCALE);
    rgb_set_rgb(&status_led, 0, (uint8_t)(level * 255u / 100u), 0);

    if (print_due(now)) {
        printf("[MIC] level = %3u %%  rms = %9.1f  p2p = %8ld  dc = %9.1f\n",
               level, st.rms, (long)st.peak_to_peak, st.dc_offset);
    }
}

/* ---------------- Mode 6: LCD live readings ---------------- */
static void lcd_test_enter(uint32_t now) {
    (void)now;
    if (!lcd_is_present(&lcd)) {
        printf("[LCD] no LCD found at 0x27 / 0x3F - check SDA=GP%d, SCL=GP%d, 3V3, GND\n",
               PIN_LCD_SDA, PIN_LCD_SCL);
        return;
    }
    printf("[LCD] found at 0x%02X\n", lcd.addr);
    lcd_clear(&lcd);
}

static void lcd_test_tick(uint32_t now) {
    uint16_t units = fsr_read_units(&grip_fsr);
    mic_capture(&mic, mic_buf, MIC_BLOCK_SAMPLES);
    mic_stats_t st = mic_analyse(mic_buf, MIC_BLOCK_SAMPLES);
    uint8_t level  = mic_level_percent(&st, MIC_RMS_QUIET, MIC_RMS_FULL_SCALE);

    if (print_due(now)) {   /* ~22 ms of I2C per refresh, so only 5x per second */
        char line[LCD_COLS + 1];
        snprintf(line, sizeof line, "Grip %3u /%3u", units, GRIP_TARGET_UNITS);
        lcd_print_line(&lcd, 0, line);
        snprintf(line, sizeof line, "Mic  %3u%%", level);
        lcd_print_line(&lcd, 1, line);
        printf("[LCD] \"Grip %3u /%3u\"  \"Mic %3u%%\"%s\n", units, GRIP_TARGET_UNITS, level,
               lcd_is_present(&lcd) ? "" : "  (no LCD)");
    }
}

/* ---------------- Mode 7: web game (Pico W only) ---------------- */
#if NC_HAS_WIFI
/* +1 if closing means increasing the angle, -1 otherwise */
static float grip_close_sign(void) {
    return (GRIP_CLOSED_DEG > GRIP_OPEN_DEG) ? 1.0f : -1.0f;
}

static bool         wifi_ok;
static web_screen_t game;              /* current screen = game state            */
static bool         game_wrong;        /* show "wrong answer" on the locked page */
static bool         game_again;        /* show "TRY AGAIN" on the welcome page   */
static uint32_t     game_t0;           /* time the current state was entered     */
static uint32_t     game_last_step;
static uint32_t     game_last_publish;
/* Riddle answer events. In MS3 these come from the voice recognition;
 * for now they are typed in the serial monitor. */
static bool         req_unlock, req_wrong, req_relock;

static void game_set(web_screen_t s, uint32_t now) {
    game = s;
    game_t0 = now;
}

static void web_test_enter(uint32_t now) {
    if (!wifi_ok) {
        printf("[WEB] Wi-Fi did not start - this mode is unavailable\n");
        return;
    }
    printf("[WEB] Join Wi-Fi \"%s\" (password \"%s\") and open http://%s\n",
           WIFI_SSID, WIFI_PASSWORD, web_ip());
    printf("[WEB] Riddle answer (until MS3 voice): u = correct, x = wrong, r = re-lock\n");

    servo_set_angle(&gripper, GRIP_OPEN_DEG);
    motor_stop(&reward_motor);
    rgb_off(&status_led);
    game_wrong = false;
    game_again = false;
    req_unlock = req_wrong = req_relock = false;
    (void)web_take_start();            /* ignore a Start pressed earlier */
    game_last_step = now;
    game_last_publish = 0;
    game_set(WEB_SCREEN_LOCKED, now);
}

/* Serial keys that stand in for the riddle answer */
static void web_test_key(int c) {
    if (c == 'u' || c == 'U') req_unlock = true;
    if (c == 'x' || c == 'X') req_wrong  = true;
    if (c == 'r' || c == 'R') req_relock = true;
}

static void web_test_tick(uint32_t now) {
    if (!wifi_ok) return;

    uint16_t    units = fsr_read_units(&grip_fsr);
    int         err   = diff_units(units, GRIP_TARGET_UNITS);
    web_arrow_t arrow = web_get_arrow(now);
    bool        start = web_take_start();

    if (req_relock) {
        printf("[WEB] re-locked\n");
        web_test_enter(now);
        return;
    }

    switch (game) {
    case WEB_SCREEN_LOCKED:
        if (req_wrong) {
            req_wrong = false;
            game_wrong = true;
            printf("[WEB] wrong answer -> page shows the error\n");
        }
        if (req_unlock) {
            req_unlock = false;
            game_wrong = false;
            game_set(WEB_SCREEN_WELCOME, now);
            printf("[WEB] correct answer -> UNLOCKED, Welcome page\n");
        }
        break;

    case WEB_SCREEN_WELCOME:
        if (start) {
            game_again = false;
            rgb_set(&status_led, RGB_RED);
            game_set(WEB_SCREEN_ADJUST, now);
            printf("[WEB] START -> Adjustment mode (red)\n");
        }
        break;

    case WEB_SCREEN_ADJUST:
        if (arrow != WEB_ARROW_NONE) {
            if ((now - game_last_step) >= WEB_STEP_MS) {
                game_last_step = now;
                float dir = (arrow == WEB_ARROW_CLOSE) ? grip_close_sign() : -grip_close_sign();
                servo_step(&gripper, dir * WEB_STEP_DEG);
            }
        } else if (abs(err) <= GRIP_TOL_ENTER) {
            /* in the zone AND the user has let go of the arrows */
            rgb_set(&status_led, RGB_BLUE);
            game_set(WEB_SCREEN_HOLD, now);
            printf("[WEB] target reached -> HOLD (blue)\n");
        }
        break;

    case WEB_SCREEN_HOLD:
        if (abs(err) > GRIP_TOL_HOLD) {
            rgb_flash(&status_led, RGB_RED, RGB_YELLOW, 200);
            motor_ccw(&reward_motor, MOTOR_FAIL_SPEED_PCT);
            game_set(WEB_SCREEN_FAIL, now);
            printf("[WEB] force left the zone -> FAILURE\n");
        } else if ((now - game_t0) >= GRIP_HOLD_TIME_MS) {
            rgb_set(&status_led, RGB_GREEN);
            motor_cw(&reward_motor, MOTOR_REWARD_SPEED_PCT);
            game_set(WEB_SCREEN_SUCCESS, now);
            printf("[WEB] held 5 s -> SUCCESS, reward released\n");
        }
        break;

    case WEB_SCREEN_SUCCESS:
        if ((now - game_t0) >= REWARD_MOTOR_TIME_MS) {
            motor_stop(&reward_motor);
        }
        if (start) {                       /* "Play again" */
            motor_stop(&reward_motor);
            servo_set_angle(&gripper, GRIP_OPEN_DEG);
            rgb_set(&status_led, RGB_RED);
            game_set(WEB_SCREEN_ADJUST, now);
            printf("[WEB] play again -> Adjustment mode\n");
        }
        break;

    case WEB_SCREEN_FAIL:
        if ((now - game_t0) >= FAIL_MOTOR_TIME_MS) {
            motor_stop(&reward_motor);
            servo_set_angle(&gripper, GRIP_OPEN_DEG);   /* release the crystal */
            rgb_off(&status_led);
            game_again = true;
            game_set(WEB_SCREEN_WELCOME, now);
            printf("[WEB] reset -> Welcome page shows TRY AGAIN\n");
        }
        break;
    }

    /* Keep the page up to date */
    if ((now - game_last_publish) >= WEB_PUBLISH_MS) {
        game_last_publish = now;
        uint32_t hold_left = 0;
        if (game == WEB_SCREEN_HOLD) {
            uint32_t held = now - game_t0;
            hold_left = (held < GRIP_HOLD_TIME_MS) ? GRIP_HOLD_TIME_MS - held : 0;
        }
        web_status_t st = {
            .screen       = game,
            .wrong_answer = game_wrong,
            .try_again    = game_again,
            .units        = units,
            .target       = GRIP_TARGET_UNITS,
            .tolerance    = GRIP_TOL_ENTER,
            .units_max    = FSR_UNITS_MAX,
            .servo_deg    = servo_get_angle(&gripper),
            .hold_left_ms = hold_left,
        };
        web_publish(&st);
    }

    if (print_due(now)) {
        printf("[WEB] %-7s units = %3u  arrow = %-5s  servo = %5.1f deg  requests = %lu\n",
               web_screen_name(game), units, web_arrow_name(arrow),
               servo_get_angle(&gripper), (unsigned long)web_request_count());
    }
}
#endif /* NC_HAS_WIFI */

/* ------------------------------------------------------------------ */
/* Mode dispatch                                                       */
/* ------------------------------------------------------------------ */
typedef struct {
    void (*enter)(uint32_t now);
    void (*tick)(uint32_t now);
} mode_handlers_t;

static const mode_handlers_t HANDLERS[MODE_COUNT] = {
    { servo_test_enter, servo_test_tick },
    { motor_test_enter, motor_test_tick },
    { rgb_test_enter,   rgb_test_tick   },
    { fsr_test_enter,   fsr_test_tick   },
    { mic_test_enter,   mic_test_tick   },
    { lcd_test_enter,   lcd_test_tick   },
#if NC_HAS_WIFI
    { web_test_enter,   web_test_tick   },
#endif
};

/* Put every actuator in a harmless state before changing mode */
static void outputs_safe(void) {
    motor_stop(&reward_motor);
    rgb_off(&status_led);
    servo_set_angle(&gripper, GRIP_OPEN_DEG);
    lcd_clear(&lcd);
}

static void print_help(void) {
    printf("\n=== Neural Calibrator - MS2 driver tests (Team 74) ===\n");
    for (int i = 0; i < MODE_COUNT; i++) {
        printf("  %d : %s%s\n", i + 1, MODE_NAMES[i], (i == (int)mode) ? "   <- current" : "");
    }
    printf("  n : next mode (or press the mode button)\n  h : this help\n");
#if NC_HAS_WIFI
    if (wifi_ok) {
        printf("  Wi-Fi \"%s\" / \"%s\" -> http://%s  (mode 7: u/x/r = riddle answer)\n",
               WIFI_SSID, WIFI_PASSWORD, web_ip());
    } else {
        printf("  Wi-Fi FAILED to start\n");
    }
#else
    printf("  (plain Pico build: no Wi-Fi web interface)\n");
#endif
    printf("\n");
}

static void switch_mode(test_mode_t new_mode, uint32_t now) {
    outputs_safe();
    lcd_resync();                    /* every mode change starts with a clean LCD */
    mode = new_mode;
    printf("\n>>> MODE %d: %s\n", (int)mode + 1, MODE_NAMES[mode]);
    /* show the active mode on the LCD (mode 6 overwrites it with live data) */
    static const char *const LCD_MODE_NAMES[MODE_COUNT] = {
        "Servo sweep", "DC motor", "RGB status LED", "FSR -> blue LED",
        "Mic -> green LED", "LCD live data",
#if NC_HAS_WIFI
        "Web game",
#endif
    };
    char line[LCD_COLS + 1];
    snprintf(line, sizeof line, "Mode %d", (int)mode + 1);
    lcd_print_line(&lcd, 0, line);
    lcd_print_line(&lcd, 1, LCD_MODE_NAMES[mode]);
    HANDLERS[mode].enter(now);
}

int main(void) {
    stdio_init_all();

    button_init(&mode_btn, PIN_BTN_MODE, BTN_MODE_ACTIVE_HIGH);

    servo_init(&gripper, PIN_SERVO, SERVO_MIN_PULSE_US, SERVO_MAX_PULSE_US);
    servo_set_limits(&gripper, GRIP_OPEN_DEG, GRIP_CLOSED_DEG);

    motor_init(&reward_motor, PIN_MOTOR_IN1, PIN_MOTOR_IN2, PIN_MOTOR_EN);
    rgb_init(&status_led, PIN_RGB_R, PIN_RGB_G, PIN_RGB_B, RGB_COMMON_ANODE);

    fsr_init(&grip_fsr, PIN_FSR, FSR_FILTER_ALPHA);
    fsr_set_calibration(&grip_fsr, FSR_RAW_ZERO, FSR_RAW_FULL, FSR_UNITS_MAX);

    mic_init(&mic, PIN_MIC_SCK, PIN_MIC_WS, PIN_MIC_SD, MIC_SAMPLE_RATE_HZ);

    lcd_init(&lcd, LCD_I2C_PORT, PIN_LCD_SDA, PIN_LCD_SCL, LCD_I2C_ADDR);
    lcd_print_line(&lcd, 0, "Neural");
    lcd_print_line(&lcd, 1, "Calibrator  T74");

#if NC_HAS_WIFI
    /* Wi-Fi access point + web server run in the background from here on */
    wifi_ok = web_init(WIFI_SSID, WIFI_PASSWORD, WEB_RIDDLE, WEB_ARROW_TIMEOUT_MS);
#endif

    sleep_ms(1500);   /* give the USB serial monitor time to connect */
    uint32_t now = to_ms_since_boot(get_absolute_time());
    print_help();
    /* start in a mode that does not move the servo, so a USB-powered
     * servo cannot brown out the Pico straight after reset */
    switch_mode(MODE_RGB, now);

    while (true) {
        now = to_ms_since_boot(get_absolute_time());

        /* ---- inputs: mode button + serial commands ---- */
        bool next = button_pressed_event(&mode_btn, now);

        int c = getchar_timeout_us(0);
        if (c != PICO_ERROR_TIMEOUT) {
            if (c == 'n' || c == 'N') {
                next = true;
            } else if (c >= '1' && c <= '0' + MODE_COUNT) {
                switch_mode((test_mode_t)(c - '1'), now);
            } else if (c == 'h' || c == 'H' || c == '?') {
                print_help();
            } else if (mode == MODE_MOTOR) {
                motor_test_key(c);
            }
#if NC_HAS_WIFI
            else if (mode == MODE_WEB) {
                web_test_key(c);
            }
#endif
        }
        if (next) {
            switch_mode((test_mode_t)((mode + 1) % MODE_COUNT), now);
        }

        /* ---- processing + outputs for the active test ---- */
        HANDLERS[mode].tick(now);
        rgb_update(&status_led, now);

        sleep_ms(LOOP_PERIOD_MS);
    }
}
