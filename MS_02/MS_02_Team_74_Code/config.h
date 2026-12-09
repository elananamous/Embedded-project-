/*
 * CSEN701 - Milestone 2 - Team 74 - "The Neural Calibrator"
 * config.h : every pin number and tuning constant lives here,
 *            so hardware changes never require touching the drivers.
 *
 * ---------------------------------------------------------------------------
 * WIRING (physical pin numbers in brackets)
 * ---------------------------------------------------------------------------
 *  Servo (gripper)      signal -> GP15 [20]
 *                       V+     -> VBUS 5 V [40]  (NOT the Pico 3V3 pin)
 *                       GND    -> GND rail
 *                       100-470 uF capacitor across 5 V / GND if the Pico resets
 *
 *  DRV8833 (DC motor)   AIN1 -> GP16 [21]   AIN2 -> GP17 [22]
 *                       AOUT1 / AOUT2 -> the two motor wires
 *                       VM (or VCC) -> EXTERNAL 6 V supply +
 *                       GND -> supply - AND the Pico GND rail (common ground)
 *                       STBY / SLP / EEP pin (if the module has one) -> 3V3
 *                       The DRV8833 has no EN pin, so PIN_MOTOR_EN is -1 and
 *                       the driver puts the PWM directly on AIN1/AIN2.
 *                       (TB6612FNG / L298N instead: EN/PWM -> GP20 [26].)
 *
 *  16x2 LCD (I2C)       SDA -> GP4 [6]   SCL -> GP5 [7]
 *                       VCC -> VBUS 5 V [40], GND -> GND
 *                       (backpack pulls SDA/SCL to 5 V - an I2C level
 *                       shifter is the fully correct fix)
 *                       If the text is invisible, turn the blue contrast pot.
 *
 *  RGB LED              R -> 220 ohm -> GP18 [24]
 *                       G -> 220 ohm -> GP19 [25]
 *                       B -> 220 ohm -> GP20 [26]
 *                       Longest leg -> GND (common cathode)
 *                                  or 3V3 (common anode, set RGB_COMMON_ANODE 1)
 *
 *  FSR (grip force)     3V3 -> FSR -> GP26/ADC0 [31] -> 10 kOhm -> GND
 *
 *  Microphone INMP441   SCK -> GP10 [14], WS -> GP11 [15], SD -> GP12 [16]
 *  (I2S digital)        VDD -> 3V3, GND -> GND, L/R -> GND (left channel)
 *
 *  Mode button          GP14 [19] -> button -> 3V3  (positive logic, as MS1)
 *
 *  GP23, GP24, GP25, GP29 are intentionally unused: on the Pico W they belong
 *  to the Wi-Fi chip, so this wiring moves to the Pico W unchanged.
 * ---------------------------------------------------------------------------
 */
#ifndef CONFIG_H
#define CONFIG_H

/* ---------------- Pins ---------------- */
#define PIN_SERVO               15
#define PIN_MOTOR_IN1           16
#define PIN_MOTOR_IN2           17
#define PIN_MOTOR_EN            -1      /* DRV8833 / L9110S have no EN pin; 20 for TB6612FNG / L298N */
#define LCD_I2C_PORT            i2c0    /* GP4/GP5 belong to I2C0 */
#define PIN_LCD_SDA             4
#define PIN_LCD_SCL             5
#define LCD_I2C_ADDR            0       /* 0 = auto-detect 0x27 / 0x3F */
#define PIN_RGB_R               18
#define PIN_RGB_G               19
#define PIN_RGB_B               20
#define PIN_FSR                 26      /* must be an ADC pin (26-28) */
#define PIN_MIC_SCK             10      /* INMP441 I2S bit clock          */
#define PIN_MIC_WS              11      /* word select: must be SCK + 1   */
#define PIN_MIC_SD              12      /* serial data from the mic       */
#define PIN_BTN_MODE            14
#define BTN_MODE_ACTIVE_HIGH    true    /* button to 3V3 with pull-down */

/* ---------------- RGB LED ---------------- */
#define RGB_COMMON_ANODE        0     /* 1 if the LED's long leg goes to 3V3 */

/* ---------------- Servo / gripper ---------------- */
/* Pulse widths for 0 and 180 degrees. SG90/MG90S are usually 500-2400 us;
 * shrink this range if the servo buzzes at the ends. */
#define SERVO_MIN_PULSE_US      500
#define SERVO_MAX_PULSE_US      2400
/* Mechanical safety limits of the gripper. Measure them on the real arm
 * and tighten these so the servo can never force the jaws past their stops. */
#define GRIP_OPEN_DEG           20.0f
#define GRIP_CLOSED_DEG         160.0f

/* ---------------- DC motor ---------------- */
#define MOTOR_REWARD_SPEED_PCT  60      /* reward chute speed; mode 2 starts here (+/- change it live) */
#define MOTOR_FAIL_SPEED_PCT    60      /* CCW speed for the failure cue */
#define MOTOR_KICK_MS           150     /* 100 % burst before a slow speed, to start turning */

/* ---------------- FSR ---------------- */
/* The spec uses "units" (target 180 +/- 5). We map the filtered ADC value
 * linearly onto 0..FSR_UNITS_MAX. CALIBRATE: run test mode 4 and note the
 * raw value with no press (-> FSR_RAW_ZERO) and with a firm squeeze
 * (-> FSR_RAW_FULL). */
#define FSR_RAW_ZERO            350     /* measured ~260-300 unpressed with the 6 V supply grounded */
#define FSR_RAW_FULL            3500
#define FSR_UNITS_MAX           255
#define FSR_FILTER_ALPHA        0.2f    /* 0..1, smaller = smoother/slower */

/* Grip target zone with hysteresis: enter Hold when within TOL_ENTER,
 * fail Hold only when outside the wider TOL_HOLD, so noise alone can't fail. */
#define GRIP_TARGET_UNITS       180
#define GRIP_TOL_ENTER          5
#define GRIP_TOL_HOLD           8
#define GRIP_HOLD_TIME_MS       5000    /* success after 5 s in Hold (spec) */
#define FAIL_MOTOR_TIME_MS      5000    /* CCW for 5 s on failure (spec)    */
#define REWARD_MOTOR_TIME_MS    650     /* half a turn of the reward chute at MOTOR_REWARD_SPEED_PCT (tuned 2026-11-22) */

/* ---------------- Microphone ---------------- */
#define MIC_SAMPLE_RATE_HZ      16000   /* INMP441 needs >= ~8 kHz         */
#define MIC_BLOCK_SAMPLES       512     /* 32 ms of audio per block        */
/* Loudness scale (RMS in 24-bit sample counts, shown on a dB scale).
 * CALIBRATE in test mode 5 from the printed rms values:
 *   MIC_RMS_QUIET      = rms in a quiet room          -> 0 %
 *   MIC_RMS_FULL_SCALE = rms of a loud clap nearby    -> 100 %
 * Measured 2026-11-22: quiet ~45k-105k, talking ~110k-230k, clap 0.5M-2.6M */
#define MIC_RMS_QUIET           80000.0f
#define MIC_RMS_FULL_SCALE      1500000.0f

/* ---------------- Wi-Fi / web interface (Pico W builds only) ---------------- */
/* The Pico W creates this network; join it and open http://192.168.4.1 */
#define WIFI_SSID               "NeuralCalibrator-74"
#define WIFI_PASSWORD           "crystal74"      /* WPA2: at least 8 characters */
/* Shown on the locked screen. Pick a riddle whose answer is ONE short, distinct
 * word - that word is what the MS3 voice recognition will listen for.
 * No double quotes or backslashes (it is sent inside JSON). */
#define WEB_RIDDLE              "I speak without a mouth and hear without ears. " \
                                "I have no body, but I come alive with the wind. What am I?"
#define WEB_ARROW_TIMEOUT_MS    300     /* arrow released if no command for this long */
#define WEB_STEP_MS             30      /* servo moves one step every 30 ms while held */
#define WEB_STEP_DEG            1.0f    /* ...by this many degrees (about 33 deg/s)    */
#define WEB_PUBLISH_MS          50      /* how often the page's data is refreshed      */

/* ---------------- Test harness timing ---------------- */
#define LOOP_PERIOD_MS          5
#define PRINT_PERIOD_MS         200

#endif /* CONFIG_H */
