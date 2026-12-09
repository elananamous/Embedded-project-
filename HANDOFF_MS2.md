# HANDOFF: CSEN701 Milestone 2, Team 74, "The Neural Calibrator"

You are picking up work from a cloud Claude chat. Read this whole file before acting.
**Deadline: Monday 23 Nov 2026, 11:59 PM.** Work fast, keep changes small, and ask the
user before any edit to existing team code.

The user (student) is on Windows. Repo root: `C:\Users\hp\OneDrive\Desktop\Blink`.
Pico C/C++ SDK at `C:\VSARM\sdk\pico\pico-sdk`, found through `PICO_SDK_PATH`. Builds use
CMake with Makefiles (the existing team build folder `build_pico` contains a `Makefile`).
Board in hand: plain **Raspberry Pi Pico** for MS2 (Pico W comes in MS3).

---

## 1. What MS2 requires (from the official brief)

Hardware: all parts bought, wired per datasheet, and fixed on the project body.

Code:
- A **driver (.h + .c pair) for every sensor and actuator**.
- **Sensors:** dummy Embedded-C code that reads each sensor through its driver and verifies
  it by at least one of:
  (a) an actuator or LED reacting (analog sensor: LED brightness varies with the input), or
  (b) an **LCD showing the sensor data**.
- **Actuators:** functional code that dummy-controls and **varies the performance** of each
  actuator (angles, speeds, directions) through its driver.
- C or C++; extra libraries are allowed.

Modeling: a MATLAB **Stateflow** model showing **Concurrency, Orthogonality, Broadcasting
and Hierarchy**.

Submission (GitHub repo from MS1, everything inside a folder named `MS_02`):
1. `MS_02_Team_74_Video.mp4`: a 2-minute narrated video showing every sensor and actuator
   working.
2. `MS_02_Team_74_Code/`: the C/C++ code **and its CMakeLists.txt** in a single folder.
3. `MS_02_Team_74_Diagram.slx`: the Stateflow model.
4. `MS_02_Prompts.txt`: the prompts used (NOT whole chat histories).

There is no grading for MS2. Only the submission and its format count.

## 2. The project (Project 1: The Neural Calibrator)

The user unlocks a web UI by speaking a riddle answer into the **microphone**. They then press
**Start** and use web arrows to close a **servo** gripper on a "crystal" containing an
**FSR**. The goal is to hold the force at **180 ± 5 units**.
- The **RGB LED** shows the state: Red = adjust, Blue = hold (5 s timer), Green = success,
  Red/Yellow flash = fail.
- **Success:** a **DC motor** turns CW to release the reward.
- **Fail:** the DC motor turns CCW for 5 s, the servo opens fully, and "Try again" appears.
- Web and Wi-Fi are **MS3**. MS2 only needs each part working on its own. A 16x2 **I2C LCD**
  is used to display sensor values.

## 3. What is in the Blink folder

```
Blink\
  main.c, CMakeLists.txt          <- MS1 project (ms01_led_buttons). Leave it alone.
  MS_02\
    MS_02_Team_74_Code\           <- TEAM'S MS2 PROJECT (not written by the cloud chat)
      main.c, config.h, lwipopts.h, CMakeLists.txt, pico_sdk_import.cmake, README.md
      drivers\ button, dc_motor, fsr, lcd1602, mic, rgb_led, servo (.c/.h)
      net\ dhcp_server, web_server, web_page.h      (MS3-style Wi-Fi UI)
      build_pico\ms02_neural_calibrator.uf2         (it ALREADY BUILDS)
    MS_02_Team_74_Tests\          <- 6 stand-alone component tests from the cloud chat
                                     (exists only after the user extracts
                                      MS_02_Team_74_Tests.zip; full source in the Appendix)
    build_MS_02_diagram.m         <- MATLAB script that generates the .slx
```

The team project's `config.h` holds the real wiring. The test folder's `drivers/pins.h`
was matched to it:

| Part | Pin(s) | Power / notes |
|---|---|---|
| Servo (gripper) | GP16 | V+ on external 5 V, common GND, 470 µF capacitor recommended. Limits 20°..160°, pulse 500..2400 µs |
| DRV8833 + DC motor | AIN1 GP18, AIN2 GP19 | VM on external 5 V, EEP/SLP on 3V3, common GND, no EN pin |
| 16x2 I2C LCD (PCF8574) | SDA GP4, SCL GP5 (i2c0) | VCC on **3V3** (not 5 V, because of the pull-ups). Address auto-detected (0x27/0x3F) |
| RGB LED (common cathode) | R GP10, G GP11, B GP12 | 220–330 Ω per leg |
| FSR | GP26 / ADC0 | 3V3 → FSR → GP26 → 10 kΩ → GND |
| MAX9814 mic (analog) | GP27 / ADC1 | VDD 3V3, GAIN and AR floating |
| Mode button | GP14 | to 3V3, pull-down, active high |

## 4. Your tasks, in order

### Task A: Decide which code to submit (ask the user to confirm)
1. Read `MS_02_Team_74_Code\README.md`, `main.c` and `config.h`.
2. Check them against Section 1. Does the team program have a test mode for **every** part
   (LCD, RGB LED, FSR, mic, servo, DC motor)? Does each sensor mode verify through the LED
   or LCD? Does each actuator mode vary angle, speed and direction? Is there a .h/.c driver
   per part?
3. Report to the user in a short table: part → covered? (mode number / how) → gap.
4. **If it covers everything:** the team project IS the submission. `MS_02_Team_74_Tests` is
   only an optional debugging aid. Go to Task B.
5. **If there are gaps:** propose the smallest fix, and get the user's OK before touching
   team code. Two options:
   - Add the missing test mode to the team `main.c`, using the team's own drivers. This is
     preferred because it keeps one program and one style.
   - Or ship the stand-alone tests **inside** the submission folder as
     `MS_02_Team_74_Code\component_tests\`. Its drivers share file names with the team's
     (servo.c, fsr.c and so on), so it must stay in its own subfolder with its own drivers.
     Its CMakeLists must be turned into a sub-project: drop
     `include(pico_sdk_import.cmake)`, `project(...)` and `pico_sdk_init()`, then add
     `add_subdirectory(component_tests)` to the team CMakeLists **after** its
     `pico_sdk_init()`. Check that target names don't clash.

### Task B: Build and flash
- Team project: it already has `build_pico`. Rebuild with `cmake --build build_pico`, or
  reconfigure the same way it was configured (check `build_pico\CMakeCache.txt` for
  `CMAKE_GENERATOR` and `PICO_BOARD`). Note: `net\` uses the Wi-Fi chip. Check that the code
  compiles and runs on a **plain Pico** (look for `#if` guards / `PICO_CYW43_SUPPORTED` /
  `PICO_BOARD`). If it needs a Pico W to run, tell the user.
- Stand-alone tests (if used): from `MS_02\MS_02_Team_74_Tests` run
  `cmake -B build -G "MinGW Makefiles"` then `cmake --build build`. If that generator fails,
  try `"Unix Makefiles"` or whatever `build_pico\CMakeCache.txt` shows. The result is 6
  `.uf2` files. **This code has never been compiled for the Pico** (it was only
  syntax-checked on Linux with stub headers), so fix any compile errors you hit.
- Flashing: hold BOOTSEL, plug in USB, and copy the `.uf2` to the RPI-RP2 drive. Serial
  output is on USB at 115200 baud.

### Task C: Test with the user, one part at a time
Order: **LCD → RGB LED → FSR → mic → servo → DC motor.** For each part, say what the user
should see, ask what they actually see, and debug. Hints:
- LCD backlight on but no text: turn the contrast potentiometer on the backpack.
- RGB colours inverted: set `RGB_COMMON_ANODE` to 1.
- Before the servo test, check that 20°–160° doesn't force the gripper past its mechanical
  stops. Narrow the limits if it does.
- FSR: calibrate `FSR_RAW_ZERO` / `FSR_RAW_FULL` in the team `config.h` from real readings.
- Mic: tune the full-scale RMS (about 400 counts) from serial readings.

### Task D: Remaining deliverables (remind the user)
- **Stateflow:** the user runs `build_MS_02_diagram.m` in MATLAB Online, with line 24 set to
  `MS_02_Team_74_Diagram`. Use the **latest** version of the script (it contains
  `addTransV`, and Manual is ordered Closing / Idle / Opening). Earlier versions drew
  overlapping orange-warning arrows. The chart already shows hierarchy, a parallel Session
  with 4 regions (orthogonality/concurrency), and send() events (broadcasting).
- **Video:** 2 minutes, narrated, showing each part. Film during Task C.
- **Prompts file:** `MS_02\MS_02_Prompts.txt`, listing the prompts only.
- **GitHub:** put the 4 deliverables inside `MS_02\` in the team's MS1 repo. Don't commit
  `build*` folders (check `.gitignore`).

## 5. Rules
- Don't modify `MS_02_Team_74_Code` or the MS1 files without the user's OK.
- Keep all pins in one place (`config.h` / `pins.h`). Don't hard-code pins elsewhere.
- Keep the code in C with the Pico SDK (no Arduino, no MicroPython).
- Be brief and concrete. The user is a student working against a deadline tonight.

---

## Appendix: full source of `MS_02_Team_74_Tests` (from the cloud chat)

Use this to recreate the folder if the zip isn't on the PC. Path for each file:
`Blink\MS_02\MS_02_Team_74_Tests\<path>`.

### `CMakeLists.txt`

```cmake
cmake_minimum_required(VERSION 3.13)

# Board: plain Raspberry Pi Pico for Milestone 2.
# For Milestone 3 (Wi-Fi web page) change this to pico_w.
set(PICO_BOARD pico CACHE STRING "Board type")

# Pull in the Pico SDK (must come before project())
include(pico_sdk_import.cmake)

project(MS_02_Team_74_Tests C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()

# ---------------------------------------------------------------------------
# Driver sources (.h/.c pairs) shared by every test program
# ---------------------------------------------------------------------------
set(DRIVER_DIR ${CMAKE_CURRENT_LIST_DIR}/drivers)
set(DRIVER_SOURCES
    ${DRIVER_DIR}/servo.c
    ${DRIVER_DIR}/dc_motor.c
    ${DRIVER_DIR}/fsr.c
    ${DRIVER_DIR}/max9814.c
    ${DRIVER_DIR}/lcd_i2c.c
    ${DRIVER_DIR}/rgb_led.c
)

# ---------------------------------------------------------------------------
# Helper: one executable (.uf2) per test program
# ---------------------------------------------------------------------------
function(add_ms02_test name)
    add_executable(${name} ${CMAKE_CURRENT_LIST_DIR}/tests/${name}.c ${DRIVER_SOURCES})

    target_include_directories(${name} PRIVATE ${DRIVER_DIR})

    target_link_libraries(${name}
        pico_stdlib
        hardware_pwm
        hardware_adc
        hardware_i2c
        hardware_clocks
    )

    # printf() goes to the USB serial port (no USB-UART adapter needed)
    pico_enable_stdio_usb(${name} 1)
    pico_enable_stdio_uart(${name} 0)

    # creates the .uf2 file you drag onto the Pico
    pico_add_extra_outputs(${name})
endfunction()

add_ms02_test(test_lcd)
add_ms02_test(test_servo)
add_ms02_test(test_dc_motor)
add_ms02_test(test_fsr)
add_ms02_test(test_mic)
add_ms02_test(test_rgb_led)
```

### `drivers/pins.h`

```c
/*
 * pins.h - One place for every pin used in the project.
 * Matches the team's wiring in MS_02_Team_74_Code/config.h, so the test
 * programs and the main program run on the SAME breadboard unchanged.
 *
 * Pin numbers are GPx numbers (printed on the back of the Pico),
 * physical pin numbers 1-40 are in [brackets].
 */
#ifndef PINS_H
#define PINS_H

/* ---------- Gripper servo (PWM) ---------- */
/* V+ -> external 5 V, GND -> common GND (shared with the Pico) */
#define PIN_SERVO          16   /* GP16 [21] */

/* ---------- DRV8833 H-bridge -> reward DC motor ---------- */
/* VM -> external 5 V, EEP/SLP -> 3V3, GND -> common GND */
#define PIN_MOTOR_IN1      18   /* GP18 [24] -> AIN1 */
#define PIN_MOTOR_IN2      19   /* GP19 [25] -> AIN2 */

/* ---------- FSR (analog) ---------- */
/* 3V3 -> FSR -> GP26 -> 10 kOhm -> GND */
#define PIN_FSR            26   /* GP26 = ADC0 [31] */
#define FSR_ADC_INPUT      0

/* ---------- MAX9814 analog microphone ---------- */
/* OUT -> GP27, VDD -> 3V3, GND -> GND (GAIN and AR left floating) */
#define PIN_MIC            27   /* GP27 = ADC1 [32] */
#define MIC_ADC_INPUT      1

/* ---------- 16x2 I2C LCD ---------- */
/* VCC -> 3V3 [36] (NOT 5 V: the backpack pull-ups would put 5 V on SDA/SCL) */
#define LCD_I2C_PORT       i2c0
#define PIN_LCD_SDA        4    /* GP4 [6] */
#define PIN_LCD_SCL        5    /* GP5 [7] */

/* ---------- RGB status LED (each leg through 220-330 ohm) ---------- */
#define PIN_LED_R          10   /* GP10 [14] */
#define PIN_LED_G          11   /* GP11 [15] */
#define PIN_LED_B          12   /* GP12 [16] */

/* Set to 1 if your RGB LED is COMMON-ANODE (long leg on 3.3V),
 * keep 0 if it is COMMON-CATHODE (long leg on GND). */
#define RGB_COMMON_ANODE   0

#endif /* PINS_H */
```

### `drivers/dc_motor.c`

```c
/*
 * dc_motor.c - DC motor driver through the DRV8833 H-bridge.
 *
 * PWM frequency is 20 kHz (above human hearing, so the motor does not whine).
 * 125 MHz / 6250 = 20 kHz  ->  wrap = 6249.
 */
#include "dc_motor.h"
#include "pico/stdlib.h"
#include "hardware/pwm.h"
#include "hardware/clocks.h"

#define MOTOR_PWM_FREQ_HZ  20000

static uint s_in1, s_in2;
static uint s_wrap;
static int  s_speed = 0;

static void set_pin_level(uint pin, uint level)
{
    pwm_set_gpio_level(pin, level);
}

void dc_motor_init(uint pin_in1, uint pin_in2)
{
    s_in1 = pin_in1;
    s_in2 = pin_in2;

    gpio_set_function(s_in1, GPIO_FUNC_PWM);
    gpio_set_function(s_in2, GPIO_FUNC_PWM);

    s_wrap = clock_get_hz(clk_sys) / MOTOR_PWM_FREQ_HZ - 1;

    pwm_config cfg = pwm_get_default_config();
    pwm_config_set_clkdiv(&cfg, 1.0f);
    pwm_config_set_wrap(&cfg, s_wrap);

    /* IN1 and IN2 may be on the same slice (GP18/GP19 are) or different
     * slices - initialise both to be safe. */
    pwm_init(pwm_gpio_to_slice_num(s_in1), &cfg, true);
    pwm_init(pwm_gpio_to_slice_num(s_in2), &cfg, true);

    dc_motor_coast();
}

void dc_motor_set(int speed_percent)
{
    if (speed_percent > 100)  speed_percent = 100;
    if (speed_percent < -100) speed_percent = -100;
    s_speed = speed_percent;

    uint duty = (uint)((s_wrap + 1) * (uint)(speed_percent < 0 ? -speed_percent : speed_percent) / 100);

    if (speed_percent > 0) {          /* forward: IN1 = PWM, IN2 = 0 */
        set_pin_level(s_in2, 0);
        set_pin_level(s_in1, duty);
    } else if (speed_percent < 0) {   /* reverse: IN1 = 0, IN2 = PWM */
        set_pin_level(s_in1, 0);
        set_pin_level(s_in2, duty);
    } else {                          /* coast */
        set_pin_level(s_in1, 0);
        set_pin_level(s_in2, 0);
    }
}

void dc_motor_forward(uint8_t speed_percent) { dc_motor_set((int)speed_percent); }
void dc_motor_reverse(uint8_t speed_percent) { dc_motor_set(-(int)speed_percent); }
void dc_motor_coast(void)                    { dc_motor_set(0); }

void dc_motor_brake(void)
{
    s_speed = 0;
    set_pin_level(s_in1, s_wrap + 1);   /* 100 % high */
    set_pin_level(s_in2, s_wrap + 1);
}

int dc_motor_get_speed(void)
{
    return s_speed;
}

void dc_motor_release_reward(void)
{
    dc_motor_forward(REWARD_RELEASE_SPEED);
    sleep_ms(REWARD_RELEASE_MS);
    dc_motor_brake();
    sleep_ms(100);
    dc_motor_coast();
}

void dc_motor_failure_cue(void)
{
    dc_motor_reverse(60);
    sleep_ms(5000);
    dc_motor_brake();
    sleep_ms(100);
    dc_motor_coast();
}
```

### `drivers/dc_motor.h`

```c
/*
 * dc_motor.h - Driver for the reward-release DC motor through a DRV8833.
 *
 * DRV8833 truth table (one channel):
 *   IN1   IN2   result
 *   PWM   0     forward (CW),  speed = duty cycle
 *   0     PWM   reverse (CCW), speed = duty cycle
 *   0     0     coast (free spin, stop)
 *   1     1     brake (fast stop)
 */
#ifndef DC_MOTOR_H
#define DC_MOTOR_H

#include <stdint.h>
#include "pico/types.h"

/* How long the motor spins forward to release one coin.
 * Tune this to your 3D-printed reward mechanism. */
#define REWARD_RELEASE_MS     1500
#define REWARD_RELEASE_SPEED  80     /* percent */

void dc_motor_init(uint pin_in1, uint pin_in2);

/* speed_percent: -100 .. +100
 *   > 0  -> clockwise (forward)
 *   < 0  -> counter-clockwise (reverse)
 *   = 0  -> coast */
void dc_motor_set(int speed_percent);

void dc_motor_forward(uint8_t speed_percent);
void dc_motor_reverse(uint8_t speed_percent);
void dc_motor_coast(void);
void dc_motor_brake(void);
int  dc_motor_get_speed(void);

/* Ready-made actions from the project description */
void dc_motor_release_reward(void);          /* CW for REWARD_RELEASE_MS */
void dc_motor_failure_cue(void);             /* CCW for 5 seconds */

#endif /* DC_MOTOR_H */
```

### `drivers/fsr.c`

```c
/*
 * fsr.c - FSR driver using the RP2040 12-bit ADC.
 */
#include "fsr.h"
#include "pico/stdlib.h"
#include "hardware/adc.h"

#define ADC_VREF   3.3f
#define ADC_MAX    4095.0f

static uint s_adc_input;

void fsr_init(uint pin, uint adc_input)
{
    s_adc_input = adc_input;
    adc_init();
    adc_gpio_init(pin);          /* disables digital functions on the pin */
}

uint16_t fsr_read_raw(void)
{
    adc_select_input(s_adc_input);

    uint32_t sum = 0;
    for (int i = 0; i < FSR_SAMPLES; i++) {
        sum += adc_read();
        sleep_us(50);
    }
    return (uint16_t)(sum / FSR_SAMPLES);
}

float fsr_read_voltage(void)
{
    return fsr_read_raw() * ADC_VREF / ADC_MAX;
}

uint8_t fsr_read_percent(void)
{
    return (uint8_t)((fsr_read_raw() * 100u) / 4095u);
}
```

### `drivers/fsr.h`

```c
/*
 * fsr.h - Driver for the Force Sensing Resistor inside the gripper.
 *
 * Wiring: 3.3V -> FSR -> GP26 (ADC0) -> 10k resistor -> GND
 * More force = lower FSR resistance = higher voltage = higher reading.
 */
#ifndef FSR_H
#define FSR_H

#include <stdint.h>
#include "pico/types.h"

#define FSR_SAMPLES   16      /* readings averaged per call (reduces noise) */

void     fsr_init(uint pin, uint adc_input);
uint16_t fsr_read_raw(void);       /* 0 .. 4095 (12-bit ADC) */
float    fsr_read_voltage(void);   /* 0.0 .. 3.3 V */
uint8_t  fsr_read_percent(void);   /* 0 .. 100 % of full scale */

#endif /* FSR_H */
```

### `drivers/lcd_i2c.c`

```c
/*
 * lcd_i2c.c - 16x2 LCD over I2C (PCF8574 backpack), 4-bit mode.
 *
 * PCF8574 bit mapping used by almost all "LCD1602 I2C" backpacks:
 *   P0 = RS, P1 = RW, P2 = EN, P3 = backlight, P4..P7 = LCD D4..D7
 */
#include "lcd_i2c.h"
#include <string.h>
#include "pico/stdlib.h"

#define LCD_RS          0x01
#define LCD_RW          0x02
#define LCD_EN          0x04
#define LCD_BACKLIGHT   0x08

/* HD44780 commands */
#define CMD_CLEAR        0x01
#define CMD_ENTRY_MODE   0x06   /* cursor moves right, no display shift */
#define CMD_DISPLAY_ON   0x0C   /* display on, cursor off, blink off */
#define CMD_FUNCTION_4B  0x28   /* 4-bit, 2 lines, 5x8 font */
#define CMD_SET_DDRAM    0x80

static i2c_inst_t *s_i2c = NULL;
static uint8_t     s_addr = 0;
static uint8_t     s_backlight = LCD_BACKLIGHT;
static bool        s_present = false;

static void i2c_write_byte(uint8_t val)
{
    i2c_write_blocking(s_i2c, s_addr, &val, 1, false);
}

static void pulse_enable(uint8_t val)
{
    i2c_write_byte(val | LCD_EN);
    sleep_us(1);
    i2c_write_byte(val & ~LCD_EN);
    sleep_us(50);
}

static void write_nibble(uint8_t nibble_high, uint8_t mode)
{
    uint8_t val = (nibble_high & 0xF0) | mode | s_backlight;
    i2c_write_byte(val);
    pulse_enable(val);
}

static void send(uint8_t value, uint8_t mode)
{
    write_nibble(value & 0xF0, mode);
    write_nibble((uint8_t)(value << 4), mode);
}

static void command(uint8_t cmd)  { send(cmd, 0); }
static void write_char(char c)    { send((uint8_t)c, LCD_RS); }

static bool device_at(uint8_t addr)
{
    uint8_t dummy = 0;
    /* timeout so a missing LCD never hangs the program */
    int r = i2c_write_timeout_us(s_i2c, addr, &dummy, 1, false, 2000);
    return r >= 0;
}

bool lcd_init(i2c_inst_t *i2c, uint sda_pin, uint scl_pin)
{
    s_i2c = i2c;
    i2c_init(s_i2c, 100 * 1000);               /* 100 kHz */
    gpio_set_function(sda_pin, GPIO_FUNC_I2C);
    gpio_set_function(scl_pin, GPIO_FUNC_I2C);
    gpio_pull_up(sda_pin);
    gpio_pull_up(scl_pin);

    /* find the LCD: try the common addresses first, then scan the bus */
    const uint8_t common[] = {0x27, 0x3F};
    s_present = false;
    for (unsigned i = 0; i < sizeof(common) && !s_present; i++) {
        if (device_at(common[i])) { s_addr = common[i]; s_present = true; }
    }
    for (uint8_t a = 0x20; a <= 0x3F && !s_present; a++) {
        if (device_at(a)) { s_addr = a; s_present = true; }
    }
    if (!s_present) return false;

    sleep_ms(50);                              /* LCD power-up time */

    /* HD44780 4-bit initialisation sequence (datasheet figure 24) */
    write_nibble(0x30, 0); sleep_ms(5);
    write_nibble(0x30, 0); sleep_us(150);
    write_nibble(0x30, 0); sleep_us(150);
    write_nibble(0x20, 0); sleep_us(150);      /* switch to 4-bit */

    command(CMD_FUNCTION_4B);
    command(CMD_DISPLAY_ON);
    command(CMD_ENTRY_MODE);
    lcd_clear();
    return true;
}

bool    lcd_is_present(void)  { return s_present; }
uint8_t lcd_get_address(void) { return s_addr; }

void lcd_clear(void)
{
    if (!s_present) return;
    command(CMD_CLEAR);
    sleep_ms(2);                               /* clear is slow */
}

void lcd_set_cursor(uint8_t row, uint8_t col)
{
    if (!s_present) return;
    static const uint8_t row_offset[] = {0x00, 0x40};
    if (row > 1)  row = 1;
    if (col > 15) col = 15;
    command(CMD_SET_DDRAM | (row_offset[row] + col));
}

void lcd_print(const char *text)
{
    if (!s_present) return;
    while (*text) write_char(*text++);
}

void lcd_print_line(uint8_t row, const char *text)
{
    if (!s_present) return;
    char buf[17];
    size_t n = strlen(text);
    if (n > 16) n = 16;
    memcpy(buf, text, n);
    memset(buf + n, ' ', 16 - n);              /* pad to erase old text */
    buf[16] = '\0';
    lcd_set_cursor(row, 0);
    lcd_print(buf);
}

void lcd_print_bar(uint8_t row, uint8_t blocks)
{
    if (!s_present) return;
    if (blocks > 16) blocks = 16;
    lcd_set_cursor(row, 0);
    for (uint8_t i = 0; i < 16; i++) {
        write_char(i < blocks ? (char)0xFF : ' ');   /* 0xFF = full block */
    }
}

void lcd_backlight(bool on)
{
    if (!s_present) return;
    s_backlight = on ? LCD_BACKLIGHT : 0;
    i2c_write_byte(s_backlight);
}
```

### `drivers/lcd_i2c.h`

```c
/*
 * lcd_i2c.h - Driver for a 16x2 HD44780 LCD with a PCF8574 I2C backpack.
 *
 * The driver auto-detects the I2C address (0x27 or 0x3F are the common ones).
 * If no LCD is found, every lcd_* call silently does nothing, so the other
 * tests still run without an LCD connected.
 */
#ifndef LCD_I2C_H
#define LCD_I2C_H

#include <stdbool.h>
#include <stdint.h>
#include "hardware/i2c.h"

/* returns true if an LCD answered on the bus */
bool lcd_init(i2c_inst_t *i2c, uint sda_pin, uint scl_pin);
bool lcd_is_present(void);
uint8_t lcd_get_address(void);

void lcd_clear(void);
void lcd_set_cursor(uint8_t row, uint8_t col);   /* row 0..1, col 0..15 */
void lcd_print(const char *text);
/* clears one row and writes text on it (max 16 chars, rest padded) */
void lcd_print_line(uint8_t row, const char *text);
/* draws a horizontal bar of 0..16 blocks on the given row */
void lcd_print_bar(uint8_t row, uint8_t blocks);
void lcd_backlight(bool on);

#endif /* LCD_I2C_H */
```

### `drivers/max9814.c`

```c
/*
 * max9814.c - MAX9814 analog microphone read through the ADC.
 */
#include "max9814.h"
#include <math.h>
#include "pico/stdlib.h"
#include "hardware/adc.h"

#define SAMPLE_PERIOD_US  (1000000u / MIC_SAMPLE_RATE_HZ)   /* 125 us */
#define MAX_BLOCK         1024

static uint s_adc_input;

void max9814_init(uint pin, uint adc_input)
{
    s_adc_input = adc_input;
    adc_init();
    adc_gpio_init(pin);          /* disables digital functions on the pin */
}

void max9814_read_samples(uint16_t *buf, uint count)
{
    adc_select_input(s_adc_input);
    absolute_time_t next = get_absolute_time();
    for (uint i = 0; i < count; i++) {
        buf[i] = adc_read();     /* one conversion takes ~2 us */
        next = delayed_by_us(next, SAMPLE_PERIOD_US);
        sleep_until(next);       /* keeps an even 8 kHz sample rate */
    }
}

float max9814_read_rms(uint count)
{
    static uint16_t buf[MAX_BLOCK];
    if (count > MAX_BLOCK) count = MAX_BLOCK;
    if (count == 0) return 0.0f;

    max9814_read_samples(buf, count);

    /* remove the DC offset (the quiet level) ... */
    float mean = 0.0f;
    for (uint i = 0; i < count; i++) mean += buf[i];
    mean /= (float)count;

    /* ... then measure how far the signal swings around it */
    float sum_sq = 0.0f;
    for (uint i = 0; i < count; i++) {
        float d = (float)buf[i] - mean;
        sum_sq += d * d;
    }
    return sqrtf(sum_sq / (float)count);
}
```

### `drivers/max9814.h`

```c
/*
 * max9814.h - Driver for the MAX9814 analog microphone amplifier.
 *
 * Wiring: OUT -> an ADC pin (GP26-GP28), VDD -> 3.3V, GND -> GND.
 * The output sits at about half supply (~1.25 V) when quiet and swings
 * around it with sound. The driver samples it with the ADC, removes that
 * DC offset and returns the loudness (RMS) of the remaining signal.
 *
 * For Milestone 2 we only prove the microphone hears sound. Recognising
 * the riddle answer is a Milestone 3 feature built on max9814_read_samples().
 */
#ifndef MAX9814_H
#define MAX9814_H

#include <stdint.h>
#include "pico/types.h"

#define MIC_SAMPLE_RATE_HZ  8000

void max9814_init(uint pin, uint adc_input);

/* Fills `buf` with `count` raw 12-bit ADC samples taken at MIC_SAMPLE_RATE_HZ. */
void max9814_read_samples(uint16_t *buf, uint count);

/* Reads `count` samples and returns the RMS amplitude in ADC counts
 * (DC removed). Quiet room ~5-20, talking ~50-200, clap ~300+. */
float max9814_read_rms(uint count);

#endif /* MAX9814_H */
```

### `drivers/rgb_led.c`

```c
/*
 * rgb_led.c - RGB LED driver. Each colour pin is a PWM output with
 * 256 brightness levels (wrap = 255) at roughly 4.9 kHz (no visible flicker).
 */
#include "rgb_led.h"
#include "pins.h"
#include "pico/stdlib.h"
#include "hardware/pwm.h"
#include "hardware/clocks.h"

static uint s_r, s_g, s_b;

static void init_pwm_pin(uint pin)
{
    gpio_set_function(pin, GPIO_FUNC_PWM);
    pwm_config cfg = pwm_get_default_config();
    /* 125 MHz / 100 / 256 ~= 4.9 kHz  (clock divider must be < 256) */
    pwm_config_set_clkdiv(&cfg, 100.0f);
    pwm_config_set_wrap(&cfg, 255);
    pwm_init(pwm_gpio_to_slice_num(pin), &cfg, true);
}

static void write_level(uint pin, uint8_t value)
{
#if RGB_COMMON_ANODE
    value = 255 - value;     /* common anode: LOW = on */
#endif
    /* wrap is 255, so level 256 = always high = full brightness */
    pwm_set_gpio_level(pin, value == 255 ? 256 : value);
}

void rgb_led_init(uint pin_r, uint pin_g, uint pin_b)
{
    s_r = pin_r; s_g = pin_g; s_b = pin_b;
    init_pwm_pin(s_r);
    init_pwm_pin(s_g);
    init_pwm_pin(s_b);
    rgb_led_off();
}

void rgb_led_set(uint8_t r, uint8_t g, uint8_t b)
{
    write_level(s_r, r);
    write_level(s_g, g);
    write_level(s_b, b);
}

void rgb_led_off(void)    { rgb_led_set(0, 0, 0); }
void rgb_led_red(void)    { rgb_led_set(255, 0, 0); }
void rgb_led_blue(void)   { rgb_led_set(0, 0, 255); }
void rgb_led_green(void)  { rgb_led_set(0, 255, 0); }
void rgb_led_yellow(void) { rgb_led_set(255, 120, 0); }

void rgb_led_error_flash(int times, uint32_t period_ms)
{
    for (int i = 0; i < times; i++) {
        rgb_led_red();
        sleep_ms(period_ms / 2);
        rgb_led_yellow();
        sleep_ms(period_ms / 2);
    }
    rgb_led_off();
}
```

### `drivers/rgb_led.h`

```c
/*
 * rgb_led.h - Driver for the RGB status LED (PWM on each colour).
 */
#ifndef RGB_LED_H
#define RGB_LED_H

#include <stdint.h>
#include "pico/types.h"

void rgb_led_init(uint pin_r, uint pin_g, uint pin_b);

/* each colour 0 (off) .. 255 (full brightness) */
void rgb_led_set(uint8_t r, uint8_t g, uint8_t b);
void rgb_led_off(void);

/* Colours used by the project's states */
void rgb_led_red(void);      /* Adjustment mode */
void rgb_led_blue(void);     /* Hold mode */
void rgb_led_green(void);    /* Success */
void rgb_led_yellow(void);   /* used in the error flash */

/* Error cue: flash red / yellow `times` times */
void rgb_led_error_flash(int times, uint32_t period_ms);

#endif /* RGB_LED_H */
```

### `drivers/servo.c`

```c
/*
 * servo.c - Micro servo driver (gripper).
 *
 * PWM setup: the PWM counter is clocked at 1 MHz (1 tick = 1 us) and wraps
 * at 20000 ticks -> 20 ms period = 50 Hz, which is what hobby servos expect.
 * The "level" we write is then simply the pulse width in microseconds.
 */
#include "servo.h"
#include "pico/stdlib.h"
#include "hardware/pwm.h"
#include "hardware/clocks.h"

static uint  s_slice;
static uint  s_channel;
static float s_angle = 0.0f;

void servo_init(uint pin)
{
    gpio_set_function(pin, GPIO_FUNC_PWM);
    s_slice   = pwm_gpio_to_slice_num(pin);
    s_channel = pwm_gpio_to_channel(pin);

    pwm_config cfg = pwm_get_default_config();
    /* divide system clock (125 MHz) down to 1 MHz */
    pwm_config_set_clkdiv(&cfg, (float)clock_get_hz(clk_sys) / 1000000.0f);
    pwm_config_set_wrap(&cfg, 20000 - 1);           /* 20 ms period */
    pwm_init(s_slice, &cfg, true);

    servo_set_angle(GRIPPER_OPEN_ANGLE);
}

void servo_set_pulse_us(uint16_t pulse_us)
{
    if (pulse_us < SERVO_MIN_PULSE_US) pulse_us = SERVO_MIN_PULSE_US;
    if (pulse_us > SERVO_MAX_PULSE_US) pulse_us = SERVO_MAX_PULSE_US;
    pwm_set_chan_level(s_slice, s_channel, pulse_us);
}

void servo_set_angle(float angle_deg)
{
    if (angle_deg < 0.0f)   angle_deg = 0.0f;
    if (angle_deg > 180.0f) angle_deg = 180.0f;
    s_angle = angle_deg;

    float pulse = SERVO_MIN_PULSE_US +
                  (angle_deg / 180.0f) * (SERVO_MAX_PULSE_US - SERVO_MIN_PULSE_US);
    servo_set_pulse_us((uint16_t)(pulse + 0.5f));
}

float servo_get_angle(void)
{
    return s_angle;
}

void servo_move_smooth(float target_deg, float step_deg, uint32_t step_delay_ms)
{
    if (step_deg <= 0.0f) step_deg = 1.0f;
    float a = s_angle;

    while (a != target_deg) {
        if (a < target_deg) {
            a += step_deg;
            if (a > target_deg) a = target_deg;
        } else {
            a -= step_deg;
            if (a < target_deg) a = target_deg;
        }
        servo_set_angle(a);
        sleep_ms(step_delay_ms);
    }
}

void servo_gripper_open(void)
{
    servo_move_smooth(GRIPPER_OPEN_ANGLE, 2.0f, 15);
}

void servo_gripper_close(void)
{
    servo_move_smooth(GRIPPER_CLOSED_ANGLE, 2.0f, 15);
}
```

### `drivers/servo.h`

```c
/*
 * servo.h - Driver for the micro servo that opens/closes the gripper.
 * Uses hardware PWM at 50 Hz (20 ms period), pulse 0.5 ms .. 2.5 ms.
 */
#ifndef SERVO_H
#define SERVO_H

#include <stdint.h>
#include "pico/types.h"

/* Pulse width limits in microseconds. If your servo buzzes or does not
 * reach its ends, narrow these (e.g. 600 .. 2400). */
#define SERVO_MIN_PULSE_US  500
#define SERVO_MAX_PULSE_US  2400

/* Gripper positions in degrees. Tune these to your 3D-printed gripper
 * so it never pushes against its own mechanical stop. */
#define GRIPPER_OPEN_ANGLE    20.0f
#define GRIPPER_CLOSED_ANGLE  160.0f

void  servo_init(uint pin);
void  servo_set_pulse_us(uint16_t pulse_us);
void  servo_set_angle(float angle_deg);          /* 0 .. 180 */
float servo_get_angle(void);

/* Move smoothly from the current angle to target_deg.
 * step_deg = degrees per step, step_delay_ms = wait between steps
 * (bigger delay = slower movement). */
void  servo_move_smooth(float target_deg, float step_deg, uint32_t step_delay_ms);

void  servo_gripper_open(void);
void  servo_gripper_close(void);

#endif /* SERVO_H */
```

### `tests/test_dc_motor.c`

```c
/*
 * test_dc_motor.c - Actuator test: reward-release DC motor via DRV8833.
 *
 * Shows full functionality and VARIED performance:
 *   1. forward (CW) at 30 %, 60 %, 100 %
 *   2. reverse (CCW) at 30 %, 60 %, 100 %
 *   3. smooth speed ramp up / down
 *   4. the two real project actions:
 *        - reward release  (CW, REWARD_RELEASE_MS)
 *        - failure cue     (CCW for 5 seconds)
 *
 * Remember: the 6V supply must be plugged into the DRV8833 VM pin and its
 * GND connected to the Pico GND, otherwise the motor will not move.
 */
#include <stdio.h>
#include "pico/stdlib.h"
#include "pins.h"
#include "dc_motor.h"
#include "lcd_i2c.h"

static void show(const char *line1, int speed)
{
    char line2[17];
    const char *dir = speed > 0 ? "CW " : (speed < 0 ? "CCW" : "---");
    snprintf(line2, sizeof line2, "%s speed %3d%%", dir, speed < 0 ? -speed : speed);
    lcd_print_line(0, line1);
    lcd_print_line(1, line2);
    printf("[MOTOR] %-16s %s %d%%\n", line1, dir, speed);
}

static void stop_and_wait(uint32_t ms)
{
    dc_motor_brake();
    sleep_ms(100);
    dc_motor_coast();
    show("Stopped", 0);
    sleep_ms(ms);
}

int main(void)
{
    stdio_init_all();
    sleep_ms(2000);

    lcd_init(LCD_I2C_PORT, PIN_LCD_SDA, PIN_LCD_SCL);
    dc_motor_init(PIN_MOTOR_IN1, PIN_MOTOR_IN2);

    lcd_print_line(0, "MS2 DC motor");
    lcd_print_line(1, "Reward release");
    printf("=== MS2 DC motor (reward release) test ===\n");
    sleep_ms(3000);

    const int speeds[] = {30, 60, 100};

    while (true) {
        /* 1. forward at different speeds */
        for (int i = 0; i < 3; i++) {
            dc_motor_forward((uint8_t)speeds[i]);
            show("Forward", speeds[i]);
            sleep_ms(2000);
        }
        stop_and_wait(1000);

        /* 2. reverse at different speeds */
        for (int i = 0; i < 3; i++) {
            dc_motor_reverse((uint8_t)speeds[i]);
            show("Reverse", -speeds[i]);
            sleep_ms(2000);
        }
        stop_and_wait(1000);

        /* 3. smooth ramp up and down (forward) */
        show("Ramp up/down", 0);
        for (int s = 0; s <= 100; s += 5) {
            dc_motor_forward((uint8_t)s);
            show("Ramp up", s);
            sleep_ms(120);
        }
        for (int s = 100; s >= 0; s -= 5) {
            dc_motor_forward((uint8_t)s);
            show("Ramp down", s);
            sleep_ms(120);
        }
        stop_and_wait(1000);

        /* 4a. project action: release one coin */
        show("REWARD release", REWARD_RELEASE_SPEED);
        dc_motor_release_reward();
        stop_and_wait(1500);

        /* 4b. project action: failure cue (CCW 5 s) */
        show("FAILURE cue 5s", -60);
        dc_motor_failure_cue();
        stop_and_wait(3000);
    }
}
```

### `tests/test_fsr.c`

```c
/*
 * test_fsr.c - Sensor test: Force Sensing Resistor (grip pressure).
 *
 * Verified BOTH ways the MS2 brief allows:
 *   (a) LED brightness: the RGB LED's red channel gets brighter as you press
 *   (b) LCD: raw ADC value, voltage and a pressure bar are displayed
 * Values are also printed on the USB serial monitor.
 */
#include <stdio.h>
#include "pico/stdlib.h"
#include "pins.h"
#include "fsr.h"
#include "lcd_i2c.h"
#include "rgb_led.h"

int main(void)
{
    stdio_init_all();
    sleep_ms(2000);

    lcd_init(LCD_I2C_PORT, PIN_LCD_SDA, PIN_LCD_SCL);
    fsr_init(PIN_FSR, FSR_ADC_INPUT);
    rgb_led_init(PIN_LED_R, PIN_LED_G, PIN_LED_B);

    lcd_print_line(0, "MS2 FSR test");
    lcd_print_line(1, "Press the sensor");
    printf("=== MS2 FSR test ===\n");
    sleep_ms(2000);

    while (true) {
        uint16_t raw     = fsr_read_raw();
        float    volts   = raw * 3.3f / 4095.0f;
        uint8_t  percent = (uint8_t)((raw * 100u) / 4095u);

        /* (b) LCD */
        char line1[17];
        snprintf(line1, sizeof line1, "FSR %4u %.2fV", (unsigned)raw, volts);
        lcd_print_line(0, line1);
        lcd_print_bar(1, (uint8_t)((raw * 16u) / 4095u));

        /* (a) LED brightness follows the pressure */
        rgb_led_set((uint8_t)(raw >> 4), 0, 0);      /* 0..4095 -> 0..255 */

        printf("[FSR] raw=%4u  voltage=%.2f V  pressure=%3u%%\n", (unsigned)raw, volts, (unsigned)percent);
        sleep_ms(150);
    }
}
```

### `tests/test_lcd.c`

```c
/*
 * test_lcd.c - LCD test. Run this FIRST: the other tests use the LCD to
 * display their values, so make sure it works on its own.
 *
 * If the backlight is on but no text appears, turn the blue contrast
 * screw on the back of the LCD.
 */
#include <stdio.h>
#include "pico/stdlib.h"
#include "pins.h"
#include "lcd_i2c.h"

int main(void)
{
    stdio_init_all();
    sleep_ms(2000);
    printf("=== MS2 LCD test ===\n");

    while (!lcd_init(LCD_I2C_PORT, PIN_LCD_SDA, PIN_LCD_SCL)) {
        printf("[LCD] No LCD found on I2C - check SDA=GP%d, SCL=GP%d, VCC=3V3, GND\n",
               PIN_LCD_SDA, PIN_LCD_SCL);
        sleep_ms(1000);
    }
    printf("[LCD] Found LCD at I2C address 0x%02X\n", lcd_get_address());

    char buf[17];
    snprintf(buf, sizeof buf, "LCD addr: 0x%02X", lcd_get_address());
    lcd_print_line(0, "MS2 LCD test OK");
    lcd_print_line(1, buf);
    sleep_ms(3000);

    uint32_t count = 0;
    while (true) {
        lcd_print_line(0, "Neural Calibratr");
        snprintf(buf, sizeof buf, "Count: %lu", (unsigned long)count++);
        lcd_print_line(1, buf);
        sleep_ms(500);

        if (count % 10 == 0) {           /* every 5 s: bar animation */
            lcd_print_line(0, "Bar graph test");
            for (uint8_t b = 0; b <= 16; b++) { lcd_print_bar(1, b); sleep_ms(80); }
            for (int b = 16; b >= 0; b--)     { lcd_print_bar(1, (uint8_t)b); sleep_ms(80); }
        }
    }
}
```

### `tests/test_mic.c`

```c
/*
 * test_mic.c - Sensor test: MAX9814 analog microphone.
 *
 * Proves the microphone hears sound by measuring loudness:
 *   (b) LCD line 1: loudness in %, line 2: live volume bar
 *   (a) RGB LED: green brightness follows the volume
 * Quiet room -> short bar, talking -> medium bar, clap -> full bar.
 *
 * (Recognising the riddle answer is a Milestone 3 feature.)
 */
#include <stdio.h>
#include "pico/stdlib.h"
#include "pins.h"
#include "max9814.h"
#include "lcd_i2c.h"
#include "rgb_led.h"

/* RMS (in ADC counts) shown as a full bar. If the bar is always full or
 * always empty, adjust this after looking at the serial monitor values. */
#define MIC_RMS_FULL_SCALE  400.0f
#define MIC_RMS_QUIET        10.0f   /* room noise, shown as an empty bar */

#define BLOCK_SAMPLES 256            /* 256 samples @ 8 kHz = 32 ms of audio */

int main(void)
{
    stdio_init_all();
    sleep_ms(2000);

    lcd_init(LCD_I2C_PORT, PIN_LCD_SDA, PIN_LCD_SCL);
    rgb_led_init(PIN_LED_R, PIN_LED_G, PIN_LED_B);
    max9814_init(PIN_MIC, MIC_ADC_INPUT);

    lcd_print_line(0, "MS2 Mic test");
    lcd_print_line(1, "Speak or clap");
    printf("=== MS2 MAX9814 microphone test ===\n");
    sleep_ms(2000);

    while (true) {
        float rms = max9814_read_rms(BLOCK_SAMPLES);

        float level = (rms - MIC_RMS_QUIET) / (MIC_RMS_FULL_SCALE - MIC_RMS_QUIET);
        if (level < 0.0f) level = 0.0f;
        if (level > 1.0f) level = 1.0f;

        char line1[17];
        snprintf(line1, sizeof line1, "Mic level %3d%%", (int)(level * 100.0f));
        lcd_print_line(0, line1);
        lcd_print_bar(1, (uint8_t)(level * 16.0f + 0.5f));

        rgb_led_set(0, (uint8_t)(level * 255.0f), 0);

        printf("[MIC] rms=%6.1f counts  level=%3d%%\n", rms, (int)(level * 100));
        sleep_ms(20);
    }
}
```

### `tests/test_rgb_led.c`

```c
/*
 * test_rgb_led.c - Actuator test: RGB status LED.
 *
 * Shows every colour/state the project uses, plus brightness variation:
 *   Red    = Adjustment mode
 *   Blue   = Hold mode
 *   Green  = Success
 *   Red/Yellow flashing = Error cue
 *   then a smooth fade of each colour (varied performance)
 */
#include <stdio.h>
#include "pico/stdlib.h"
#include "pins.h"
#include "rgb_led.h"
#include "lcd_i2c.h"

static void show(const char *l1, const char *l2)
{
    lcd_print_line(0, l1);
    lcd_print_line(1, l2);
    printf("[RGB] %s - %s\n", l1, l2);
}

static void fade(int channel)
{
    for (int v = 0; v <= 255; v += 5) {
        rgb_led_set(channel == 0 ? v : 0, channel == 1 ? v : 0, channel == 2 ? v : 0);
        sleep_ms(15);
    }
    for (int v = 255; v >= 0; v -= 5) {
        rgb_led_set(channel == 0 ? v : 0, channel == 1 ? v : 0, channel == 2 ? v : 0);
        sleep_ms(15);
    }
}

int main(void)
{
    stdio_init_all();
    sleep_ms(2000);

    lcd_init(LCD_I2C_PORT, PIN_LCD_SDA, PIN_LCD_SCL);
    rgb_led_init(PIN_LED_R, PIN_LED_G, PIN_LED_B);

    show("MS2 RGB LED test", "Status LED");
    sleep_ms(2000);

    while (true) {
        rgb_led_red();    show("RED",    "Adjustment mode"); sleep_ms(2000);
        rgb_led_blue();   show("BLUE",   "Hold mode");       sleep_ms(2000);
        rgb_led_green();  show("GREEN",  "Success");         sleep_ms(2000);

        show("RED/YELLOW", "Error cue");
        rgb_led_error_flash(6, 400);

        show("Fade", "Red");   fade(0);
        show("Fade", "Green"); fade(1);
        show("Fade", "Blue");  fade(2);

        rgb_led_off(); show("OFF", ""); sleep_ms(1000);
    }
}
```

### `tests/test_servo.c`

```c
/*
 * test_servo.c - Actuator test: gripper micro servo.
 *
 * Shows full functionality and VARIED performance:
 *   1. fixed positions 0, 45, 90, 135, 180 degrees
 *   2. slow smooth sweep, then fast sweep (different speeds)
 *   3. gripper open / close cycle (what the project will use)
 * The current step and angle are shown on the LCD (if connected)
 * and on the USB serial monitor.
 */
#include <stdio.h>
#include "pico/stdlib.h"
#include "pins.h"
#include "servo.h"
#include "lcd_i2c.h"

static void show(const char *line1, float angle)
{
    char line2[17];
    snprintf(line2, sizeof line2, "Angle: %3d deg", (int)angle);
    lcd_print_line(0, line1);
    lcd_print_line(1, line2);
    printf("[SERVO] %-16s angle = %.0f\n", line1, angle);
}

int main(void)
{
    stdio_init_all();
    sleep_ms(2000);                       /* time to open the serial monitor */

    lcd_init(LCD_I2C_PORT, PIN_LCD_SDA, PIN_LCD_SCL);
    servo_init(PIN_SERVO);

    lcd_print_line(0, "MS2 Servo test");
    lcd_print_line(1, "Gripper");
    printf("=== MS2 servo (gripper) test ===\n");
    sleep_ms(2000);

    const float positions[] = {0, 45, 90, 135, 180};

    while (true) {
        /* 1. fixed positions */
        for (unsigned i = 0; i < sizeof positions / sizeof positions[0]; i++) {
            servo_set_angle(positions[i]);
            show("Step position", positions[i]);
            sleep_ms(1200);
        }

        /* 2a. slow sweep 180 -> 0 */
        show("Slow sweep", servo_get_angle());
        servo_move_smooth(0, 1.0f, 30);
        show("Slow sweep done", servo_get_angle());
        sleep_ms(800);

        /* 2b. fast sweep 0 -> 180 -> 0 */
        show("Fast sweep", servo_get_angle());
        servo_move_smooth(180, 5.0f, 10);
        servo_move_smooth(0, 5.0f, 10);
        show("Fast sweep done", servo_get_angle());
        sleep_ms(800);

        /* 3. gripper open / close cycle */
        for (int i = 0; i < 2; i++) {
            servo_gripper_close();
            show("Gripper CLOSED", servo_get_angle());
            sleep_ms(1500);
            servo_gripper_open();
            show("Gripper OPEN", servo_get_angle());
            sleep_ms(1500);
        }
    }
}
```

(`pico_sdk_import.cmake` is the standard file from the Pico SDK: copy it from `C:\VSARM\sdk\pico\pico-sdk\external\pico_sdk_import.cmake`.)
