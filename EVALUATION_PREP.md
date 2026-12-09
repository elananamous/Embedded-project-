# Team 74 – Neural Calibrator: evaluation prep (29/30 Nov)

Every team member must be able to explain the code. Read this together and
open each file while you read its section.

---

## 1. The big picture (say this first)

- **Board:** Raspberry Pi Pico (RP2040), C with the Pico SDK, built with CMake.
- **One program, 6 test modes**, one per part. The **mode button (GP14)** or
  the serial monitor (`1`–`6`, `n`, `h`) switches modes. The LCD shows the
  current mode.
- **`config.h`** holds every pin number and tuning value. The drivers take the
  pins as parameters, so a wiring change never touches a driver.
- **Each part has its own driver** (`drivers/*.h` + `*.c`). The `.h` is the
  interface (what you can call), the `.c` is the implementation.
- **`main.c` is a "super-loop":** `while (true)` reads inputs (button, serial),
  calls the active mode's `tick()` function, updates the LED flashing, then
  sleeps 5 ms. Each mode has an `enter()` (run once) and a `tick()` (run every
  loop) stored in a table of **function pointers** (`HANDLERS[]`).
- **Non-blocking:** modes use `now - start >= time` checks instead of long
  `sleep_ms()`, so the button and serial keep working. Exception: the coin
  release blocks for ~0.8 s on purpose.
- **Safety on mode change:** `outputs_safe()` stops the motor, turns the LED
  off, opens the gripper and clears the LCD.

### Wiring (real, from `config.h`)

| Part | Pins | Power |
|---|---|---|
| Servo | GP15 (PWM) | external 6 V supply |
| DRV8833 + DC motor | AIN1 GP16, AIN2 GP17 | VM on external 6 V |
| RGB LED (common cathode) | R GP18, G GP19, B GP20, 220 Ω each | – |
| FSR | GP26 = ADC0, voltage divider with 10 kΩ | 3V3 |
| INMP441 mic (I2S) | SCK GP10, WS GP11, SD GP12 | 3V3 |
| 16x2 LCD (I2C) | SDA GP4, SCL GP5 (i2c0) | 5 V (VBUS) |
| Mode button | GP14 to 3V3 | internal pull-down |

**Common ground:** the 6 V supply's − is joined to the Pico GND. Without it the
motor driver's current flowed back through the LED (that's the bug we fixed).

---

## 2. Each driver – what it does and how

### PWM in one sentence (needed for servo, motor, LED)
A PWM slice counts from 0 to **wrap**, then restarts. The pin is HIGH while the
counter is below **level**. So **frequency = clock / divider / (wrap+1)** and
**duty cycle = level / (wrap+1)**.

### Servo – `servo.c`
- Hobby servos want a pulse every **20 ms (50 Hz)**; the pulse width sets the
  angle: **500 µs = 0°, 2400 µs = 180°**.
- We divide the system clock (125 MHz) down to **1 MHz**, so one count = 1 µs,
  and set **wrap = 19999** → 20 ms period. Now the **level is simply the pulse
  width in µs**.
- `servo_set_angle()`: pulse = 500 + 1900 × angle/180. The angle is **clamped
  to safety limits 20°–160°** so the gripper can't push past its stops.
- Mode 1 sweeps: closing slowly (1° per 15 ms), opening fast (4° per 15 ms) →
  shows **angle, direction and speed** changing.

### DC motor – `dc_motor.c` (DRV8833 H-bridge)
- An H-bridge lets the 6 V supply drive the motor in **both directions**; the
  Pico only sends the two logic signals AIN1/AIN2.
- Truth table: `PWM/0` = forward (CW), `0/PWM` = reverse (CCW), `0/0` = coast,
  `1/1` = brake.
- **PWM at 20 kHz** (above hearing, no whine). Wrap 999 → speed in 0.1 % steps.
- **"Slow decay"**: one input held HIGH, the other PWMs with (100 − speed) %,
  so the bridge alternates **drive / brake** instead of drive / coast. Speed
  follows the percentage more linearly and the motor keeps torque at low speed
  (DRV8833 datasheet).
- **Kick start:** 150 ms at 100 % first, then the target speed – a geared motor
  needs more force to *start* (static friction) than to keep turning.
- **Coin release (mode 2):** no position sensor, so it's **timed**: 60 % for
  650 ms (tuned by testing) = half a turn = one coin, then brake.

### RGB LED – `rgb_led.c`
- Each colour pin is PWM at **~4 kHz, wrap 255** → 256 brightness levels per
  colour, no visible flicker.
- Common cathode: HIGH = on. (For common anode the driver inverts the level.)
- `rgb_flash()` alternates two colours **without blocking**: `rgb_update()` is
  called every loop and toggles when the half-period has passed.
- Status colours: red = adjust, blue = hold, green = success, red/yellow
  flash = fail.

### FSR – `fsr.c` (analog sensor)
- FSR + 10 kΩ = **voltage divider**: pressing lowers the FSR's resistance, so
  the voltage on GP26 rises.
- RP2040 **ADC is 12-bit → 0…4095** for 0…3.3 V.
- **Oversampling:** 8 readings averaged per sample (less noise).
- **Low-pass filter (exponential moving average):**
  `filtered += alpha × (raw − filtered)` with alpha = 0.2 → smooth reading.
- **Calibration:** raw 350 (no press) … 3500 (firm) is mapped linearly to
  **0…255 "units"**. The game target is **180 ± 5 units**.
- Mode 4: units → blue LED brightness (sensor verified by an LED, as the brief
  asks for analog sensors).

### Microphone – `mic.c` + `mic_i2s.pio` (INMP441, digital)
- The INMP441 sends **24-bit digital audio over I2S**: SCK (bit clock), WS
  (left/right word select), SD (data). L/R pin on GND = it talks in the left slot.
- The RP2040 has **no I2S hardware**, so we use its **PIO** (programmable I/O):
  a tiny 8-instruction program generates SCK and WS and shifts in SD, while the
  CPU does other things.
- 16 kHz sample rate, 64 SCK per sample → SCK = 1.024 MHz; each PIO instruction
  is half an SCK period.
- The left 32-bit word is pushed to a FIFO with `push noblock` (never stalls,
  so the clock never stops and the mic stays awake). In C:
  `sample = ((int32_t)(word << 1)) >> 8` – drop the I2S 1-bit delay, keep 24
  bits, **sign-extend** (audio is signed).
- `mic_analyse()`: mean (DC offset), **RMS** (loudness), peak-to-peak.
- `mic_level_percent()`: loudness on a **decibel scale**
  (20·log10(rms/quiet)), quiet → 0 %, loud clap → 100 %, because hearing is
  logarithmic.
- Mode 5: level → green LED brightness. The raw samples are kept for MS3 (voice).

### LCD – `lcd1602.c` (HD44780 + PCF8574 I2C backpack)
- The PCF8574 turns one I2C byte into 8 pins: RS, RW, EN, backlight, D4–D7.
  So the LCD runs in **4-bit mode**: every byte is sent as two halves (nibbles),
  each latched by pulsing EN.
- **Address auto-detect:** tries 0x27 then 0x3F.
- **Init sequence** (datasheet): send "8-bit mode" three times, then "4-bit" –
  this resynchronises the LCD from any state. We re-run it on every mode change
  (`lcd_resync()`) because motor noise sometimes made it lose a nibble (garbage
  text).
- `lcd_print_line()` overwrites a whole row padded with spaces → no flicker
  (no slow clear).
- All I2C calls have **timeouts**, so a missing LCD never freezes the program.

### Button – `button.c`
- GP14 to 3V3 with the internal **pull-down** → positive logic.
- **Debouncing:** a mechanical contact bounces for a few ms. The new state is
  accepted only after it has been stable for **20 ms**. `button_pressed_event()`
  returns true **once per press** (edge detection).

---

## 3. The statechart (`MS_02_Team_74_Diagram.slx`)

- **Hierarchy:** Locked → Welcome → **Session**. Session contains regions;
  Gripper contains **Manual** (Closing / Idle / Opening); LED contains
  **FailFlash** (FlashRed / FlashYellow).
- **Orthogonality:** Session is a **parallel (AND) state** – dashed borders,
  numbers 1–4 = execution order.
- **Concurrency:** Controller, Gripper, LED and Motor are active at the same
  time.
- **Broadcasting:** the Controller **sends events** – `IN_ZONE`, `WIN`, `LOSE`,
  `RESET` – and the other regions react (LED colour, motor CW/CCW, gripper
  opens, session ends).
- Game flow: voice riddle → Welcome → Start → Adjust (red) → in zone, Hold
  (blue) → 5 s: Won (green, motor CW) / force leaves zone: Lost (flash, motor
  CCW 5 s, gripper opens) → back to Welcome.

---

## 4. Likely questions – short answers

| Question | Answer |
|---|---|
| Why PWM for the servo? | The servo reads the **pulse width** (0.5–2.4 ms every 20 ms) as the angle. |
| Why 50 Hz for the servo but 20 kHz for the motor? | The servo protocol is 50 Hz; for the motor, 20 kHz is above hearing and smooth. |
| Why an H-bridge? | The Pico pins give 3.3 V and a few mA; the motor needs 6 V, more current, and both directions. |
| Why the common ground? | Signals are measured relative to ground; separate grounds = undefined signals (we saw it: LED lit by the motor supply). |
| Why is the servo on the external supply? | Its current spikes pulled the USB 5 V down and reset the Pico. |
| Why a filter on the FSR? | ADC noise; the EMA smooths it so the hold zone (±5) isn't left by noise. |
| What is the ADC resolution? | 12 bits, 0–4095, 3.3 V reference. |
| What is I2S / I2C? | I2S: serial audio bus (clock, word select, data). I2C: 2-wire bus (SDA, SCL) with device addresses – used by the LCD. |
| Why PIO for the mic? | The RP2040 has no I2S peripheral; PIO creates the exact clock timing in hardware. |
| What is debouncing? | Ignoring the contact bounce: accept a change only after it is stable for 20 ms. |
| Is the code blocking? | Our loop is non-blocking: modes check elapsed time instead of sleeping, so inputs stay responsive. |
| How is the 180° coin release accurate without a sensor? | Timed: speed and time were tuned by testing (60 % for 650 ms). An encoder or limit switch would make it exact. |
| Where would you change a pin? | Only in `config.h`. |
| What is sign extension? | Copying the sign bit into the upper bits when making a 24-bit value 32-bit, so negative samples stay negative. |

---

## 5. Not done yet (be honest if asked)

- **AI module (voice riddle recognition)** – MS3 work. The mic driver already
  captures raw audio blocks ready for it. Plan: …(agree on it as a team).
- **Web interface** – written (`net/`), needs the **Pico W** (Wi-Fi). On the
  plain Pico it's compiled out (`NC_HAS_WIFI`).
