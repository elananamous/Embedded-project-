# MS_02 – Team 74 – The Neural Calibrator: driver tests

One firmware with a separate test mode for every sensor and actuator.

## Files

| File | Purpose |
|---|---|
| `config.h` | **All pins, limits and calibration values, plus the wiring list.** Edit this, not the drivers. |
| `drivers/servo.[ch]` | Gripper servo (50 Hz PWM, safe angle limits) |
| `drivers/dc_motor.[ch]` | Reward motor through the DRV8833 H-bridge (CW / CCW / stop / brake) |
| `drivers/rgb_led.[ch]` | Status LED (PWM colours, non-blocking flashing) |
| `drivers/fsr.[ch]` | Grip force sensor (averaging, filtering, calibration to "units") |
| `drivers/mic.[ch]` | Microphone (timed audio capture, loudness) |
| `drivers/lcd1602.[ch]` | 16x2 I2C LCD (PCF8574 backpack, 4-bit HD44780 protocol, auto-detects 0x27/0x3F) |
| `drivers/button.[ch]` | Debounced button from MS1 (selects the test mode) |
| `net/web_server.[ch]` | **Pico W only.** Wi-Fi access point and HTTP server for the "Engraved Control Tablet" (riddle, Start, arrows, live meter) |
| `net/web_page.h` | The control web page (HTML/CSS/JS, stored in flash) |
| `net/dhcp_server.[ch]` | **Pico W only.** Gives joining phones/laptops an IP address |
| `lwipopts.h` | Network stack settings (Pico W only) |
| `main.c` | Test harness |

## Build and flash

1. Open this folder in VS Code (CMake Tools) and build. You can also run
   `cmake -S . -B build -G "MinGW Makefiles"` and then `mingw32-make -C build`.
2. Hold BOOTSEL, plug in the Pico, and copy `build/ms02_neural_calibrator.uf2` onto it.
3. Open a serial monitor on the Pico's COM port (any baud rate) to see the readings.

**Board selection** (`PICO_BOARD` in `CMakeLists.txt`; delete `build/` after changing it):

| Setting | Use it for |
|---|---|
| `pico_w` (default) | The Pico W. Includes the Wi-Fi web interface and test mode 8. |
| `pico` | The plain Pico, while you wait for the Pico W. Everything except Wi-Fi works. |

Don't flash a `pico_w` build onto a plain Pico: it will try to start a Wi-Fi chip that isn't there.
The wiring is identical on both boards.

## Using the test modes

Press the mode button (GP14), or type in the serial monitor:
`n` = next mode, `1`–`8` = jump to a mode, `h` = help.

| Mode | What you should see |
|---|---|
| 1 Servo | The gripper sweeps slowly between its open and closed limits. |
| 2 Motor | The motor ramps up CW, holds, stops, then does the same CCW. |
| 3 RGB | Red (Adjustment) → Blue (Hold) → Green (Success) → red/yellow flash (Error). |
| 4 FSR | Squeezing harder makes the LED brighter (blue). Raw, filtered and unit values are printed. |
| 5 Mic | Louder sound makes the LED brighter (green). The level, RMS and peak-to-peak values are printed. |
| 6 LCD | Line 1 shows the grip force against the 180 target, line 2 shows the mic level. Both update 5 times a second. |
| 7 Grip demo | The servo closes until the FSR reads 180 ± 5 units, then the LED turns blue. Held for 5 s: green and motor CW. Squeeze or release: red/yellow flash, motor CCW for 5 s, and the gripper reopens. |
| 8 Web game (Pico W) | Join Wi-Fi **NeuralCalibrator-74** (password **crystal74**) and open **http://192.168.4.1**. See below. |

### Mode 8: the web interface

1. Choose mode 8. The page shows the **locked screen** with the riddle.
2. Voice recognition is Milestone 3. For now, type the riddle result in the serial monitor:
   `u` = correct answer (unlocks), `x` = wrong answer (the page shows the error), `r` = lock again.
3. On the **welcome page**, press **START**. The RGB LED turns red (Adjustment mode).
4. Hold **CLOSE ▶** or **◀ OPEN** to move the gripper. The meter shows the FSR live,
   and the green band is the 180 ± 5 target zone.
5. When the meter is in the zone and you let go of the arrows, the LED turns blue and a 5 s countdown starts.
   - Holding steady gives green, the motor runs CW, and the page shows SUCCESS with a "Play again" button.
   - If the force leaves the zone, the LED flashes red/yellow and the motor runs CCW for 5 s.
     The gripper then opens and the page shows "TRY AGAIN".

Safety: if the phone disconnects while an arrow is held, the gripper stops within 0.3 s.
You can change the network name, password and riddle in `config.h`.

## Calibration checklist (do this once the hardware is mounted)

1. **Servo limits.** In mode 1, if the jaws hit a stop or the servo buzzes, adjust
   `GRIP_OPEN_DEG` / `GRIP_CLOSED_DEG`. If the full travel is wrong, adjust `SERVO_MIN/MAX_PULSE_US`.
2. **FSR.** In mode 4, note the `raw` value with no press and with a firm squeeze, and put
   them in `FSR_RAW_ZERO` / `FSR_RAW_FULL`. Then check that a "correct" grip on the crystal reads about 180 units.
3. **Microphone.** In mode 5, speak normally. If the level stays near 0 % or always hits 100 %,
   change `MIC_RMS_FULL_SCALE`.
4. **RGB.** If the colours are inverted (on when they should be off), set `RGB_COMMON_ANODE 1`.
5. **Motor.** If CW and CCW are swapped, swap the two motor wires (or swap IN1/IN2 in `config.h`).
   `PIN_MOTOR_EN` is `-1` for the DRV8833 (and L9110S). Use `20` for a TB6612FNG or L298N.
6. **LCD.** If mode 6 prints "no LCD found", check the wiring (GP4/GP5, 3V3). If the LCD lights up but shows no text, turn the contrast pot on its back.
