# MS_03 – Team 74 – The Neural Calibrator

The complete escape-room station: speak the riddle's answer into the station's
microphone, the laptop AI recognises it and unlocks the web page, then close the
gripper on the crystal until the force is **180 ± 5**, hold it for **5 s**, and the
reward drops. Runs on a **Raspberry Pi Pico W** with **FreeRTOS**.

## How the parts fit together

```
 Player ──speaks──> INMP441 ─I2S/PIO/DMA─> Pico W ── Wi-Fi "NeuralCalibrator-74" ──┐
                                            │  web server 192.168.4.1               │
 Phone / laptop browser <── web page ───────┤                                        │
 Laptop: laptop/riddle_ai.py ─ GET /ai/clip (WAV) ─ Vosk model ─ GET /ai/result ────┘
```

## Folder

| Path | What it is |
|---|---|
| `main.c` | Creates the queues and tasks, starts FreeRTOS |
| `config.h` | **All pins, timings and calibration** (and the wiring list) |
| `FreeRTOSConfig.h`, `lwipopts.h` | Kernel and network-stack settings |
| `app/game_logic.c/.h` | **The game statechart** (pure C, unit-tested on the PC) |
| `app/control_task.c` | Supervisor: inputs → statechart → commands |
| `app/sensor_task.c` | FSR → force mailbox |
| `app/actuator_task.c` | Servo, DC motor sequences, RGB LED |
| `app/audio_task.c` | Records the spoken answer (DMA) into a WAV clip |
| `app/display_task.c` | LCD + serial status |
| `app/app_ipc.c/.h` | Queues, event group, mutex-protected status |
| `app/wav.c/.h` | WAV header + microphone sample conversion |
| `drivers/` | MS2 drivers: servo, dc_motor, rgb_led, fsr, mic (+ `mic_i2s.pio`), lcd1602 |
| `net/web_page.html` | **The web page** (embedded into the firmware at build time) |
| `net/web_server.c`, `net/dhcp_server.c` | Wi-Fi access point, DHCP, HTTP |
| `laptop/` | The AI program (`riddle_ai.py`): see `laptop/README.md` |
| `tests/host/` | PC unit tests for the statechart, WAV code and page embedding |
| `tools/preview_server.py` | Try the web page on the laptop without a Pico |
| `cmake/embed_page.cmake` | Turns `web_page.html` into `web_page.h` |

## FreeRTOS tasks

| Task | Priority | Period | Stack (words) | Why |
|---|---|---|---|---|
| lwIP `tcpip` (SDK) | 5 | on packets | 1024 | The web page must stay responsive; it only runs when data arrives |
| `control` | 4 | 20 ms | 1024 | Makes every game decision; must never wait behind cosmetic work |
| `sensor` | 3 | 20 ms | 512 | Grip force must be sampled while the servo moves (parallel subsystem) |
| `actuator` | 3 | 10 ms | 512 | 10 ms resolution keeps the timed 650 ms coin release accurate |
| `audio` | 2 | on request | 1024 | Burst job (2.5 s recording); must keep up with DMA but never delay control |
| `network` | 2 | once | 1024 | Starts Wi-Fi + web server, then deletes itself |
| `display` | 1 | 200 ms | 768 | LCD/log are cosmetic; lowest priority |

Each piece of hardware belongs to exactly one task. Tasks communicate only through:

- `g_event_queue`: web/serial/audio → control ("Speak", "arrow held", "AI said…")
- `g_force_mailbox`: sensor → control (1-item queue, overwritten with the newest force)
- `g_actuator_queue`: control → actuator ("close", "release reward", "LED blue"…)
- `g_audio_events`: event group (record request / clip ready / clip taken)
- the status snapshot: `app_status_*()` under a **mutex** (read by the web page and the LCD)
- `app_log()`: `printf` under a **mutex**

The only interrupt we add (DMA, microphone) just notifies `audio_task`. Waits use
`vTaskDelayUntil`, queues and event groups, never busy loops.

## The game (statechart, `app/game_logic.c`)

1. **Locked:** riddle on the page. **Speak** → **Listening** (LED purple, 2.5 s recording) → **Recognising** (laptop AI).
   - correct → **Welcome**
   - wrong → "Wrong answer"
   - silence/unsure → "Didn't catch that"
   - no AI answer in 10 s → "AI offline"
2. **Welcome:** **Start** → **Adjust** (LED red). Hold CLOSE / OPEN to move the gripper (live grip meter).
3. Force within 180 ± 5 **and** arrows released → **Hold** (LED blue, 5 s countdown).
4. Held 5 s → **Success** (LED green, reward motor turns half a turn). **PLAY AGAIN** → back to the riddle.
5. Force leaves 180 ± 15 during Hold (the FSR drifts ~13 units while held still) → **Fail** (LED red/yellow for 5 s, then gripper opens, "TRY AGAIN"). **PLAY AGAIN** → back to the riddle.
   The description's CCW motor cue is switched off (`FAIL_MOTOR_CUE 0` in `config.h`): our reward chute drops a coin in either direction.

**Reset button (GP14, the old MS2 mode button):** from any state, back to the riddle; the gripper opens and the motor stops.

**Edge cases:**
- If the phone disconnects while an arrow is held, the servo stops within 300 ms.
- Buttons pressed in the wrong state are ignored.
- PLAY AGAIN is ignored until the 5 s failure sequence has finished.
- A failed recording returns to Locked after 5 s.

## Build and flash

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DFREERTOS_KERNEL_PATH=C:/VSARM/sdk/pico/FreeRTOS-Kernel
cmake --build build
```
Copy `build/ms03_neural_calibrator.uf2` to the Pico W in BOOTSEL mode.
(FreeRTOS kernel: `git clone https://github.com/raspberrypi/FreeRTOS-Kernel C:/VSARM/sdk/pico/FreeRTOS-Kernel`.)

**Plain Pico (bench test without Wi-Fi):** build with `-DPICO_BOARD=pico` into `build_plain/`, then
drive the game from the serial monitor:

| Key | Action |
|---|---|
| `s` | Speak |
| `u` / `x` / `?` | AI correct / wrong / unclear |
| `g` | Start |
| `c` / `o` | Close / open (hold the key down) |
| `z` | Stop the gripper immediately |
| `a` | Play again |
| `r` | Reset to the riddle (same as the GP14 button) |
| `h` | Help |

## Playing

1. Power the Pico W. Join Wi-Fi **NeuralCalibrator-74** (password **crystal74**) with the laptop.
2. Start the AI: `.\laptop\.venv\Scripts\python.exe laptop\riddle_ai.py` (setup in `laptop/README.md`).
3. Open **http://192.168.4.1**, press **Speak**, say **"echo"**, and play.

## Tests

- PC unit tests: `bash tests/host/run_tests.sh`. Covers the statechart (21 tests), the WAV code (5) and the page embedding (1).
- Laptop AI: `.\laptop\.venv\Scripts\python.exe -m pytest -q laptop`. Covers the decision rules plus real speech: "echo" → correct, "hello" → wrong, silence → unclear.
- Web page without hardware: `py tools/preview_server.py`, then open http://localhost:8000.

## Calibration (`config.h`)

| What | Setting |
|---|---|
| FSR zero / full | `FSR_RAW_ZERO`, `FSR_RAW_FULL` |
| Microphone volume for the AI | `MIC_PCM_SHIFT` (check clips with `riddle_ai.py --save-clips`) |
| Coin release (half a turn) | `MOTOR_REWARD_SPEED_PCT`, `REWARD_MOTOR_TIME_MS` |
| Gripper limits | `GRIP_OPEN_DEG`, `GRIP_CLOSED_DEG` |
