# Team 74 – who explains what (6 members, 6 modes)

Ordered **easiest → hardest**. Each person owns one mode: they demo it, and
they explain its driver line by line. Everyone should still read section 0.

| # | Member | Mode | Part | Files to master | Difficulty |
|---|---|---|---|---|---|
| 1 | Member 1 | 3 | RGB LED (+ mode button + main loop) | `rgb_led.c/.h`, `button.c/.h`, `main.c` (loop) | ★☆☆☆☆ |
| 2 | Member 2 | 4 | FSR (force sensor) | `fsr.c/.h` | ★★☆☆☆ |
| 3 | Member 3 | 1 | Servo (gripper) | `servo.c/.h` | ★★☆☆☆ |
| 4 | Member 4 | 2 | DC motor + DRV8833 (coin release) | `dc_motor.c/.h` | ★★★☆☆ |
| 5 | Member 5 | 6 | 16x2 I2C LCD | `lcd1602.c/.h` | ★★★★☆ |
| 6 | Member 6 | 5 | INMP441 microphone (I2S + PIO) | `mic.c/.h`, `mic_i2s.pio` | ★★★★★ |

Put the strongest members on 5 and 6.

---

## 0. Everyone: how the program is organised

**Files**
- `config.h` – every pin and tuning number. Drivers never contain pin numbers.
- `drivers/` – one `.h` (interface: what you can call) + `.c` (implementation)
  per part.
- `main.c` – creates one object per device, then runs the test modes.

**Driver style.** Each driver has a `struct` that remembers the device's state
(e.g. `servo_t` stores pin, PWM slice, angle, limits). Every function takes a
pointer to it: `servo_set_angle(&gripper, 90)`. That way you could have two
servos with the same driver.

**Start-up (`main()`)**
1. `stdio_init_all()` – USB serial for `printf`.
2. `*_init()` for every device, with the pins from `config.h`.
3. LCD shows "Neural / Calibrator T74", wait 1.5 s, print help.
4. `switch_mode(MODE_RGB)` – start in mode 3 (doesn't move the servo).

**The super-loop** (`while (true)` at the end of `main.c`), every ~5 ms:
1. `now = to_ms_since_boot(...)` – current time in ms.
2. **Inputs:** `button_pressed_event()` → next mode. `getchar_timeout_us(0)`
   reads a serial key **without waiting** (`1`–`6` jump, `n` next, `h` help,
   motor keys in mode 2).
3. **Active mode:** `HANDLERS[mode].tick(now)`. `HANDLERS` is an array of
   `{enter, tick}` **function pointers**, one entry per mode, so adding a mode
   = adding one line.
4. `rgb_update()` – advances LED flashing.
5. `sleep_ms(5)`.

**Switching mode** (`switch_mode`): `outputs_safe()` (motor stop, LED off,
gripper open, LCD clear) → `lcd_resync()` → show "Mode N / name" on the LCD →
call the new mode's `enter()`.

**Non-blocking timing.** Instead of `sleep_ms(2000)`, modes store a start time
and check `if (now - start >= 2000)`. The loop keeps running, so the button
and serial always respond. `print_due()` limits `printf` to every 200 ms.

**PWM (used by members 1, 3, 4).** A PWM *slice* has a counter that counts
0 → **wrap** and restarts. The pin is HIGH while counter < **level**.
- frequency = clk_sys / divider / (wrap + 1)   (clk_sys = 125 MHz)
- duty cycle = level / (wrap + 1)
- The RP2040 has 8 slices × 2 channels (A, B). Two pins on the same slice share
  frequency but have their own level.

---

## 1. Member 1 – Mode 3: RGB LED (+ button + main loop) ★☆☆☆☆

**Demo:** LED shows red (Adjust) → blue (Hold) → green (Success) → red/yellow
flash (Error), 2 s each, forever.

**Wiring:** R GP18, G GP19, B GP20, each through 220 Ω. Longest leg to GND =
**common cathode** → pin HIGH = colour ON. (`RGB_COMMON_ANODE 0` in config.h.)

**`rgb_init()`**
- Puts each pin in PWM mode: `gpio_set_function(pin, GPIO_FUNC_PWM)`.
- **wrap = 255** → 256 brightness steps (8 bits per colour).
- Divider = 125 MHz / (4000 Hz × 256) ≈ 122 → **~4 kHz**: far too fast to see
  flicker.
- Initialises all three pins **before** setting colours, because GP18 and GP19
  are on the **same slice** (slice 1, channels A and B).

**`rgb_write_channel()`** – brightness 0…255 → level = value × 256 / 255.
255 becomes 256 = wrap + 1, so the pin is **always HIGH** (truly fully on).
For a common-anode LED the level is inverted (`256 − level`), because there
LOW = on.

**Colours** are `{r, g, b}` structs: `RGB_RED {255,0,0}`, `RGB_YELLOW
{255,160,0}` (green reduced so it looks yellow, not lime).

**Non-blocking flashing:** `rgb_flash(a, b, 200)` only stores the two colours
and the time. `rgb_update(now)` (called every loop) swaps colour when 200 ms
have passed. No `sleep`, so nothing else is blocked.

**Mode 3 code (`rgb_test_enter/tick` in main.c):** `rgb_step` 0…3; every
`RGB_STEP_MS = 2000` the tick does `rgb_step = (rgb_step + 1) % 4` and
`rgb_show_step()` picks the colour with a `switch`.

**Mode button (`button.c`)**
- GP14 → button → 3V3. Internal **pull-down** → released = 0, pressed = 1
  (**positive logic**, like MS1).
- **Debouncing:** a contact bounces for a few ms, which would look like many
  presses. `button_pressed_event()` restarts a timer every time the raw reading
  changes and only accepts the new state when it has been **stable for 20 ms**.
- Returns `true` **once per press** (only when the stable state changes to
  pressed) → one press = one mode.

**Questions:** What is PWM / duty cycle? Why 4 kHz? Why 256 → always on?
Common anode vs cathode? What is debouncing? Why not `sleep` in the flash?

---

## 2. Member 2 – Mode 4: FSR force sensor ★★☆☆☆

**Demo:** no press → LED off. Press harder → **blue gets brighter**. Serial
shows `raw`, `filtered`, `units`.

**Wiring – voltage divider:** 3V3 → FSR → **GP26** → 10 kΩ → GND.
V(GP26) = 3.3 × 10k / (10k + R_FSR). Pressing **lowers R_FSR**, so the voltage
**rises**. No press: R_FSR is huge → ~0 V.

**ADC:** RP2040 ADC is **12-bit** → 0…4095 for 0…3.3 V. GP26 = ADC input 0
(`adc_input = gpio − 26`). `adc_gpio_init()` disconnects the digital circuitry
from the pin. `fsr_init` refuses pins outside 26–28 (`panic`).

**Three steps from voltage to "units":**
1. **Oversampling** – `fsr_read_raw()` reads the ADC **8 times** and averages
   (random noise shrinks).
2. **Low-pass filter** – exponential moving average in `fsr_update()`:
   `filtered += alpha × (raw − filtered)` with **alpha = 0.2**. Each new
   reading moves the result 20 % of the way → smooth, slightly delayed.
   Smaller alpha = smoother but slower.
3. **Calibration** – `fsr_to_units()`: linear map from
   `FSR_RAW_ZERO = 350` (no press, measured) … `FSR_RAW_FULL = 3500` (firm) to
   **0…255 units**: `units = (raw − 350) × 255 / (3500 − 350)`, clamped.
   The game's target is **180 ± 5 units**.

**Mode 4 code (`fsr_test_tick`):** `filtered = fsr_update()`,
`units = fsr_to_units(filtered)`, `bright = units × 255 / 255`,
`rgb_set_rgb(0, 0, bright)` → blue brightness follows force. This is the
brief's "analog sensor verified by LED brightness".

**Why zero is 350, not 0:** the reading with no press was ~47, then rose to
~300 once the motor supply shared the ground (small ground offset). We
measured and set the zero above it.

**Questions:** What does the divider do? ADC resolution? Why average and
filter? What is alpha? How do you calibrate?

---

## 3. Member 3 – Mode 1: Servo (gripper) ★★☆☆☆

**Demo:** gripper **closes slowly** 20° → 160°, then **opens fast** back, and
repeats. Serial shows angle, direction, speed.

**How a hobby servo works:** it expects a pulse **every 20 ms (50 Hz)**; the
**pulse width** sets the angle: **500 µs = 0°, 2400 µs = 180°**. Its own
electronics and potentiometer hold that angle.

**`servo_init()` – the trick:**
- Divider = 125 MHz / 1 MHz = **125** → one counter tick = **1 µs**.
- **wrap = 19999** → period = 20 000 µs = **20 ms = 50 Hz**.
- Now **level = pulse width in µs**. Very readable.
- GP15 = PWM slice 7, channel B.

**`servo_write()`:** `pulse = 500 + (2400 − 500) × angle / 180`.
Example: 90° → 500 + 1900 × 0.5 = **1450 µs**.

**Safety limits:** `servo_set_limits(20, 160)` (`GRIP_OPEN_DEG` /
`GRIP_CLOSED_DEG`). `servo_set_angle()` **clamps** every angle into that range,
so no code can drive the jaws into their mechanical stops.
`servo_step(delta)` = current angle + delta, clamped.

**Mode 1 code (`servo_test_tick`):** every 15 ms, `servo_step(dir × step)`.
`step` = **1°** (slow) or **4°** (fast). When the angle reaches a limit,
**direction reverses and the speed toggles** → angle, direction **and** speed
all vary (the brief asks for this).

**Power:** the servo runs from the **external 6 V supply**, not USB. On USB
its current spikes pulled the 5 V down and **reset the Pico**.

**Questions:** Why 50 Hz? How does pulse width become an angle? Why divide to
1 MHz? Why limits? Why external power?

---

## 4. Member 4 – Mode 2: DC motor + DRV8833 (coin release) ★★★☆☆

**Demo:** enter mode 2 → after 1 s the motor turns **half a turn** and the
**coin drops**; LCD shows "Releasing coin" → "Coin released". Serial keys
show the rest: `g` spin, `s` stop, `+`/`-` speed, `d` reverse, `r` release.

**Why an H-bridge (DRV8833):** a Pico pin gives 3.3 V and a few mA; the motor
needs 6 V, much more current, and **both directions**. The H-bridge's 4
transistors connect the 6 V supply to the motor either way round; the Pico only
sends two logic signals, **AIN1 (GP16)** and **AIN2 (GP17)**.

| AIN1 | AIN2 | Motor |
|---|---|---|
| PWM | 0 | forward (CW) |
| 0 | PWM | reverse (CCW) |
| 0 | 0 | **coast** (free stop) |
| 1 | 1 | **brake** (fast stop) |

**PWM setup (`motor_pwm_pin_init`):** **20 kHz** (above human hearing, no
whine), **wrap = 999** → 1000 steps = 0.1 %. `motor_pwm_write(pct)`: level =
pct × 1000 / 100; 100 % → 1000 = wrap + 1 → always HIGH.

**"Slow decay" (`motor_apply`):** for CW, AIN1 is **always HIGH** and AIN2 is
PWM with **(100 − speed) %**. So the bridge switches between **drive** and
**brake**, not drive and coast. Result (DRV8833 datasheet): speed follows the
percentage almost linearly and the motor keeps its torque at low speed. CCW is
the mirror image.

**Kick start (`motor_test_spin` in main.c):** 150 ms at **100 %**, then the
target speed. A geared motor needs more force to *start* (static friction) than
to keep turning.

**Coin release (`motor_release_coin`):** no position sensor, so it's **timed**:
kick → **60 %** → total **650 ms** → **brake** 200 ms → coast →
`lcd_resync()`. 60 % / 650 ms = half a turn was found by testing
(`MOTOR_REWARD_SPEED_PCT`, `REWARD_MOTOR_TIME_MS` in config.h).

**Debug story worth telling:** we tried 500 Hz PWM for more low-speed torque;
the motor stopped working entirely, so we went back to 20 kHz. A missing
**common ground** between the motor supply and the Pico also caused faults.

**Questions:** Why an H-bridge? Truth table? Coast vs brake? Why 20 kHz? What
is slow decay? Why the kick? How is 180° accurate without a sensor? (Timed;
an encoder or limit switch would make it exact.)

---

## 5. Member 5 – Mode 6: 16x2 I2C LCD ★★★★☆

**Demo:** line 1 "Grip xxx /180" (FSR), line 2 "Mic xx%" (microphone), updated
5×/s. Press the FSR / clap → numbers change. (Also: every mode change shows
"Mode N / name".)

**Hardware:** an HD44780 LCD controller + a **PCF8574 I2C backpack**.
I2C = 2 wires, **SDA (GP4)** data + **SCL (GP5)** clock, 100 kHz; each device
has an **address** (ours: **0x27**). The PCF8574 turns **one I2C byte into 8
output pins**:

| Bit | 0 | 1 | 2 | 3 | 4–7 |
|---|---|---|---|---|---|
| LCD pin | RS | RW | EN | backlight | D4–D7 |

Only 4 data lines are connected → the LCD runs in **4-bit mode**: every byte
is sent as **two nibbles** (high half, then low half).

**`lcd_write_nibble()`:** byte `d = nibble | RS | backlight`, sent as **three
bytes in one I2C transaction: `d`, `d | EN`, `d`** → EN goes high then low; the
LCD latches the nibble on that falling edge. `lcd_send()` = high nibble +
low nibble. RS = 0 → **command**, RS = 1 → **character**.

**`lcd_init()`:**
1. `i2c_init` at 100 kHz, pins to I2C mode, pull-ups.
2. **Find the address:** a 1-byte write is acknowledged only if a device
   exists → try 0x27, then 0x3F. All calls have **timeouts**, so a missing LCD
   never freezes the program.
3. **Reset sequence (datasheet fig. 24):** send "8-bit mode" (0x30) **three
   times**, then 0x20 = "4-bit mode". This brings the LCD back in sync from
   **any** state.
4. Commands: `0x28` (4-bit, 2 lines, 5×8 font), `0x0C` (display on, no
   cursor), `0x01` (clear, needs 2 ms), `0x06` (cursor moves right).

**Writing text:** `lcd_set_cursor` sends `0x80 | address`; row 0 starts at
**0x00**, row 1 at **0x40**. `lcd_print_line()` writes **all 16 characters**
(text + spaces) instead of clearing → **no flicker**.

**Mode 6 code (`lcd_test_tick`):** reads FSR units and mic level every loop,
but writes the LCD only every 200 ms (`print_due`), because each refresh takes
~22 ms of I2C. `snprintf(line, 17, "Grip %3u /%3u", …)`.

**Garbage-text bug:** motor noise sometimes made the LCD miss one nibble →
every following character shifted → garbage. Fix: `lcd_resync()` (re-runs the
init sequence) on every mode change and after each coin release.

**Questions:** What is I2C / an address? What does the backpack do? Why 4-bit
mode and nibbles? What do RS and EN do? Why the init sequence? Why not clear
every time?

---

## 6. Member 6 – Mode 5: INMP441 microphone ★★★★★

**Demo:** quiet → green LED dim; talk → medium; clap → bright. Serial:
`level %`, `rms`, `p2p`.

**The sensor:** a **digital** MEMS microphone. It sends **24-bit audio
samples** over **I2S**:
- **SCK** (GP10) – bit clock, from the Pico
- **WS** (GP11) – word select: low = left channel, high = right
- **SD** (GP12) – data from the mic
- **L/R pin on GND** → the mic only talks in the **left** slot.
Each sample frame = 64 SCK cycles (32 left + 32 right). Data is MSB-first, starts
**one clock after WS changes** (I2S rule), changes on the falling edge and is
read on the rising edge.

**Why PIO:** the RP2040 has **no I2S peripheral**. **PIO** = small
programmable state machines that run their own tiny programs and drive pins
with exact timing, while the CPU does other work.

**`mic_i2s.pio` (8 instructions):** `side 0bWS SCK` sets the two clock pins on
every instruction. Each instruction = **half an SCK period**.
- Left slot (WS = 0): loop 32 × { `in pins, 1` with SCK high (read SD),
  `jmp` with SCK low }.
- Right slot (WS = 1): 32 clock cycles with `nop` (mic is silent there).
- `push noblock`: hand the 32 left bits to the CPU FIFO. **noblock** = if the
  CPU isn't reading, drop the sample but **never stop the clock** (the mic
  would power down).

**`mic_init()`:** claims a free state machine on PIO0, loads the program,
sets side-set pins (SCK, WS – **WS must be SCK + 1**), input pin SD (with a
**pull-down**, because SD is tri-stated outside the left slot), shift left
(MSB first), joins the FIFOs into **one 8-word RX FIFO**.
Clock divider = 125 MHz / (16 000 Hz × 128) ≈ 61 → **16 kHz** sample rate,
SCK = 1.024 MHz.

**`mic_capture()`:** clear the FIFO (fresh audio), then read **512 words**
(= 32 ms). For each word:
`sample = ((int32_t)(word << 1)) >> 8`
- `<< 1` drops bit 31 (the I2S one-clock delay),
- `>> 8` on a **signed** int keeps the 24 data bits and **sign-extends**
  (copies the sign bit), so negative samples stay negative.

**`mic_analyse()`:** mean (DC offset), **RMS** = √(average of
(sample − mean)²) = loudness, peak-to-peak = max − min.

**`mic_level_percent()`:** loudness on a **decibel scale**:
`dB = 20 × log10(rms / quiet)`; `MIC_RMS_QUIET` (80 000) → 0 %,
`MIC_RMS_FULL_SCALE` (1 500 000, a loud clap) → 100 %. Hearing is
logarithmic, so talking lands mid-scale.

**Mode 5 code (`mic_test_tick`):** capture 32 ms → analyse → level →
`rgb_set_rgb(0, level × 255 / 100, 0)` → green brightness follows sound.

**MS3 link:** `mic_capture()` already returns raw audio blocks → the voice
riddle recognition (AI module) will use them.

**Questions:** I2S vs I2C? Why PIO? What does `side` do? Why `noblock`? Why
the pull-down? What is sign extension? What is RMS? Why decibels?
