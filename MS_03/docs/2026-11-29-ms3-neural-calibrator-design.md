# MS3 design – Team 74 "The Neural Calibrator"

Date: 2026-11-29 · Deadline: Thu 15 Dec 2026, 23:59 · Board: Pico W clone ("RP2040 Pico W-2023")

## 1. Intent

Deliver the complete escape-room station for Milestone 3, as written in the
Project Description and the MS3 brief, so it can be demonstrated reliably and
**explained by every team member** (fully AI-generated code that the team can't
explain costs 50 % of the project grade).

The station: a riddle on a web page is answered by **speaking into the station's
microphone (INMP441)**; an **AI model on the laptop** recognises the answer and
unlocks the page; the player presses Start and uses the web arrows to close the
servo gripper on the FSR "crystal" until the force is 180 ± 5 units; holding it
5 s releases a coin (DC motor CW); leaving the zone fails (red/yellow flash,
motor CCW 5 s, gripper opens, "TRY AGAIN").

## 2. Goals

- Full game logic from the Project Description, on the Pico W.
- AI twist: audio recognition of the riddle answer, **model on the laptop**,
  audio from the **station microphone**, result drives the state machine.
- Web interface on the Pico W (existing `net/` code): locked riddle screen,
  welcome/Start, arrows, live Grip Integrity Meter, results.
- **FreeRTOS**: separate tasks with justified priorities, periods and stacks;
  queues / mutexes / event groups / task notifications; no unprotected shared
  globals; `vTaskDelay` instead of busy waits.
- Error handling for edge cases (see §7).
- Reuse every MS2 driver unchanged where possible.
- MS3 statechart (`MS_03_Team_74_Diagram.slx`) matching the implementation.

## 3. Non-goals

- No internet or cloud AI (the laptop is on the Pico's own Wi-Fi network).
- No speech recognition on the Pico itself.
- No use of the laptop's microphone.
- No enclosure work (hardware is the team's job; this design only covers wiring
  and code).

## 4. Anti-goals (failure even if it "works")

- Code the team can't explain: keep it plain C, short functions, comments that
  say *why*, one task per file.
- A demo that depends on luck: a noisy lab, a dropped Wi-Fi client or a
  mis-heard word must never leave the station stuck.

## 5. Approaches considered (decided)

| | Approach | Trade-off | Decision |
|---|---|---|---|
| A | INMP441 records on the Pico → Wi-Fi → Python + offline speech model on the laptop → verdict back to the Pico | Uses the required station mic; needs an audio endpoint and a laptop program | **Chosen** – the Project Description lists the microphone as a station input and says "the microphone listens for the riddle solution" |
| B | Web page records through the laptop's microphone | Simpler, but leaves the station mic unused – doesn't match the description | Rejected |

## 6. Architecture

```
 Player ──speaks──> INMP441 ──I2S/PIO──> Pico W ──Wi-Fi AP "NeuralCalibrator-74"──┐
                                          │  HTTP server 192.168.4.1              │
 Phone/laptop browser <── web page ───────┤                                        │
 Laptop: riddle_ai.py ──GET /ai/clip (WAV)┤ ── Vosk model ── GET /ai/result?r=... ─┘
```

### 6.1 Pico W firmware (`MS_03_Team_74_Code/`)

- Same pins as MS2 (`config.h`), board `pico_w`.
- Network: existing access point + DHCP + HTTP server, now on
  `pico_cyw43_arch_lwip_sys_freertos` (lwIP runs in its own RTOS thread).
- New HTTP endpoints:
  - `GET /cmd?a=speak` – page's "Speak" button: start a recording.
  - `GET /ai/clip` – laptop fetches the newest unprocessed clip
    (WAV, 16 kHz, 16-bit mono, 2.5 s ≈ 80 KB) or `204 No Content`.
  - `GET /ai/result?r=correct|wrong|unclear&text=<heard>` – laptop's verdict.
  - `/status` JSON gains: `listening`, `ai_online`, `heard`, `ai_msg`.

### 6.2 FreeRTOS tasks

| Task | Priority | Period / trigger | Stack | Job |
|---|---|---|---|---|
| `control_task` (supervisor / state machine) | 4 (highest app) | 20 ms (`vTaskDelayUntil`) + events | 1024 words | Runs the statechart; reads events from `event_queue`; sends commands |
| `sensor_task` | 3 | 20 ms | 512 | FSR read + filter → `force_mailbox` (length-1 queue, `xQueueOverwrite`) |
| `actuator_task` | 3 | 30 ms + `actuator_queue` | 512 | Servo stepping, motor sequences (CW release, CCW 5 s), LED colours/flash |
| `audio_task` | 2 | blocks on task notification | 1024 | Records 2.5 s from the INMP441 into the clip buffer, sets `CLIP_READY` in an event group |
| `display_task` | 1 | 200 ms | 768 | LCD lines + serial log |
| lwIP / cyw43 thread | (SDK) | – | (SDK) | HTTP; handlers only post events / read a mutex-protected status snapshot |

Priorities justified: the state machine must react first; sensing and actuation
are time-critical and run in parallel (the description's "Parallel"
subsystems: Remote Grip Control, Force Feedback Monitor); audio is a burst job;
the display is cosmetic.

Inter-task communication:
- `event_queue` (control ← web/audio/AI): `EV_SPEAK`, `EV_START`, `EV_ARROW`,
  `EV_AI_RESULT`, `EV_CLIP_TIMEOUT`.
- `force_mailbox`: latest FSR units.
- `actuator_queue`: `CMD_SERVO_DIR`, `CMD_SERVO_OPEN`, `CMD_MOTOR_RELEASE`,
  `CMD_MOTOR_FAIL`, `CMD_LED`.
- `status_mutex` around the web status snapshot; `lcd_mutex`; `print_mutex`.
- Event group `ai_events`: `CLIP_READY`, `CLIP_TAKEN`.
- No ISRs of our own (PIO is read by `audio_task`; DMA optional).

### 6.3 Laptop AI program (`MS_03_Team_74_Code/laptop/riddle_ai.py`)

- Python 3.9 (already installed), virtual environment, `vosk` + `requests`,
  model `vosk-model-small-en-us` (~40 MB, offline).
- Loop every 300 ms: `GET /ai/clip`; if a WAV arrives, recognise it with a
  **restricted grammar** (`["echo", "[unk]"]`) → `correct` if the answer word is
  heard with enough confidence, `wrong` if other speech, `unclear` if silence or
  noise → `GET /ai/result`.
- Prints what it heard (good for the demo and the video).

### 6.4 Game states (control_task = statechart)

LOCKED → (Speak) LISTENING → (clip sent) RECOGNISING →
correct: WELCOME / wrong: LOCKED + "wrong answer" / unclear: LOCKED + "didn't catch that"
WELCOME → (Start) ADJUST (red, arrows move servo) → in zone & arrows released:
HOLD (blue, 5 s) → SUCCESS (green, coin release) → waits for **PLAY AGAIN**
→ reset → LOCKED (the riddle must be solved again).
HOLD → force leaves zone: FAIL (red/yellow, motor CCW 5 s) → servo opens →
"TRY AGAIN" + **PLAY AGAIN** → reset → LOCKED. PLAY AGAIN is ignored until the
5 s failure sequence has finished. (Decided by the team, 2026-11-29.)
No DC motor on failure (team decision 2026-11-29, after the hardware test):
the reward chute drops a coin in either direction, so the CCW cue is disabled
(`FAIL_MOTOR_CUE 0`); the coin release on success is unchanged.

## 7. Edge cases

| Case | Handling |
|---|---|
| Silence / noise / mumbled word | `unclear` → stay locked, "Didn't catch that – try again" (not counted as wrong) |
| Wrong word | `wrong` → "Wrong answer" |
| Laptop program not running | No `/ai/clip` request for 3 s → `ai_online = false`; page shows "AI offline"; clip discarded after 10 s → back to LOCKED |
| Speak pressed while recording | Ignored |
| Browser disconnects while an arrow is held | Existing arrow timeout (300 ms) stops the servo |
| Gripper at its limit | Servo clamps at 20° / 160°; page shows "limit" |
| FSR not connected (reads ~0 at full close) | ADJUST shows meter at 0; a failure is never triggered from ADJUST, only from HOLD |
| Start pressed twice / during a sequence | Ignored outside WELCOME |
| Motor sequence running | Ignore new motor commands until it finishes |

## 8. Statechart (MS3)

Update the MS2 generator script → `MS_03_Team_74_Diagram.slx`: add LISTENING /
RECOGNISING states and AI result events; keep hierarchy, orthogonality,
concurrency, broadcasting; add a Scope with signal graphs (the evaluation asks
for outputs shown as graphs).

## 9. Decisions

Decided by the team (2026-11-29):
- **One fixed riddle**, answer **"echo"** (existing riddle "I speak without a
  mouth…"). AI-generated riddles were considered and rejected: the description
  only requires *recognising* the answer, and generation would need a large
  offline language model.
- Recording trigger: **"Speak" button on the web page** (reliable in a noisy
  lab; always-listening rejected because background noise would trigger it).

Builder's choices:
- Clip length 2.5 s, 16-bit (24-bit samples shifted right by 8, gain tuned in
  testing).
- FreeRTOS kernel: Raspberry Pi's RP2040 port, downloaded into
  `C:\VSARM\sdk\pico\FreeRTOS-Kernel`, found via `FREERTOS_KERNEL_PATH`.
- MS2 test modes are not carried over (MS3 is the game itself); a serial
  `diag` command prints live sensor values for debugging.

## 10. Open risks

- The clone board's Wi-Fi chip must be CYW43439-compatible (test as soon as a
  data cable is available).
- INMP441 audio quality for recognition (first hardware test: record a clip,
  play it on the laptop).
- RAM: 80 KB clip + lwIP + FreeRTOS heap must fit in 264 KB (check the map file).
