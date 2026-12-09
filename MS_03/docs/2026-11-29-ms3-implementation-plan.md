# MS3 Neural Calibrator Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Turn the MS2 driver test harness into the complete Milestone 3 station: FreeRTOS tasks running the game statechart on a Pico W, the web interface with a Speak button, and a laptop program that recognises the spoken riddle answer from the station's INMP441.

**Architecture:** The game rules live in one pure C module (`game_logic`) that is unit-tested on the PC; five FreeRTOS tasks feed it inputs and execute its outputs through queues, a mutex-protected status snapshot and an event group. The Pico W serves the web page and exposes the latest voice clip as a WAV file; `riddle_ai.py` on the laptop pulls the clip, runs Vosk offline and posts back `correct` / `wrong` / `unclear`.

**Tech Stack:** C11, Pico SDK 2.3.1 (`pico_w`), FreeRTOS-Kernel (RP2040 port, single core), lwIP raw API via `pico_cyw43_arch_lwip_sys_freertos`, PIO + DMA for I2S; host tests with MSYS2 `gcc` 16; Python 3.9 + `vosk` + `requests` + `pytest`.

**Spec:** `docs/2026-11-29-ms3-neural-calibrator-design.md`

## Global Constraints

- Board `pico_w`; pins exactly as MS2 `config.h` (servo GP15, AIN1/2 GP16/17, RGB GP18/19/20, FSR GP26, mic SCK/WS/SD GP10/11/12, LCD SDA/SCL GP4/5 i2c0, button GP14).
- Access point SSID `NeuralCalibrator-74`, password `crystal74`, IP `192.168.4.1`.
- One fixed riddle; answer word **`echo`**. Recording trigger: Speak button on the page.
- Grip target 180, enter tolerance 5, hold tolerance 8, hold 5000 ms, fail motor CCW 5000 ms at 60 %, reward release 60 % for 650 ms with a 150 ms 100 % kick.
- Clip: 16 kHz, 16-bit mono, 2.5 s = 40 000 samples (80 000 bytes + 44-byte WAV header).
- RTOS: tasks/priorities/periods/stacks as in spec §6.2; no shared global read/written by two tasks without a queue, mutex or event group; `vTaskDelay`/`vTaskDelayUntil`, never busy-wait; ISRs only notify a task.
- Code must stay explainable: plain C, one task per file, comments explain *why*.
- Submission folder `Blink/MS_03/` → `MS_03_Team_74_Code/`, `MS_03_Team_74_Diagram.slx`, `MS_03_Team_74_Video.mp4`, `MS_03_Prompts.txt`. Never commit/push from the Desktop repo (`fatayat-handasa`).

## Review Focus

1. **Laptop program not running when Speak is pressed** → page must say "AI offline" and return to the riddle within 10 s, not hang in RECOGNISING. (Test in Task 2: `test_recognising_times_out`.)
2. **Browser closes while an arrow is held** → servo must stop within 300 ms. (Task 6: arrow timeout posts `ARROW_NONE`; manual check in Task 9.)
3. **Silence or background noise recorded** → `unclear`, never `wrong`, never `correct`. (Task 7: `test_quiet_clip_is_unclear`, `test_unk_with_speech_energy_is_wrong`.)
4. **Speak or Start pressed in the wrong state / twice** → ignored. (Task 2: `test_speak_ignored_outside_locked`, `test_start_ignored_outside_welcome`.)
5. **Clip requested while it is still being recorded or already sent** → `204`, never a half-written or repeated clip. (Task 6: clip handed out only when `CLIP_READY` is set, cleared when taken.)

---

## File Structure

```
Blink/MS_03/
  MS_03_Team_74_Code/
    CMakeLists.txt              pico_w + FreeRTOS + sources, host tests excluded
    FreeRTOS_Kernel_import.cmake  copied from the kernel's RP2040 port
    FreeRTOSConfig.h            kernel settings (single core, heap_4, tick 1 kHz)
    lwipopts.h                  NO_SYS=0 settings for sys_freertos
    pico_sdk_import.cmake       from MS2
    config.h                    MS2 config + MS3 values (clip, timeouts, answer)
    main.c                      create queues/mutexes/tasks, start scheduler
    drivers/                    MS2 drivers unchanged, mic.c gains DMA capture
    app/
      game_logic.h/.c           pure statechart: game_init, game_step (host-testable)
      wav.h/.c                  WAV header + 24→16-bit conversion (host-testable)
      app_ipc.h/.c              queue/mutex/event-group handles and message types
      control_task.c            supervisor: inputs → game_step → commands
      sensor_task.c             FSR → force mailbox
      actuator_task.c           servo / motor / LED command execution
      audio_task.c              Speak → DMA recording → CLIP_READY
      display_task.c            LCD + serial status
    net/
      web_server.h/.c           AP + HTTP, posts events, serves status/clip
      dhcp_server.h/.c          unchanged
      web_page.h                page with Speak button and AI messages
    tests/host/
      test_runner.h             tiny ASSERT/RUN macros
      test_game_logic.c
      test_wav.c
      run_tests.sh              gcc build + run both
    laptop/
      decide.py                 verdict from Vosk result + clip loudness (pure)
      riddle_ai.py              poll Pico, recognise, post verdict
      test_decide.py            pytest
      requirements.txt          vosk, requests, pytest
      README.md                 setup + run steps
```

---

### Task 1: MS3 project skeleton with FreeRTOS on the Pico W

**Files:**
- Create: `Blink/MS_03/MS_03_Team_74_Code/` (copy of MS2 code folder without `build*/`), `FreeRTOSConfig.h`, `FreeRTOS_Kernel_import.cmake`
- Modify: `CMakeLists.txt`, `main.c` (replace with a minimal RTOS start), `lwipopts.h`

**Interfaces:**
- Produces: a building `pico_w` FreeRTOS project; `FREERTOS_KERNEL_PATH=C:/VSARM/sdk/pico/FreeRTOS-Kernel`.

- [ ] **Step 1:** `git clone --depth 1 https://github.com/raspberrypi/FreeRTOS-Kernel C:/VSARM/sdk/pico/FreeRTOS-Kernel`. Expected: folder contains `portable/ThirdParty/GCC/RP2040/FreeRTOS_Kernel_import.cmake`.
- [ ] **Step 2:** Copy the MS2 code folder to `Blink/MS_03/MS_03_Team_74_Code/` excluding `build/`, `build_pico/`, `.vscode/`; `git init` inside `Blink/MS_03/` with `.gitignore` containing `build*/`, `__pycache__/`, `.venv/`, `laptop/model/`.
- [ ] **Step 3:** `FreeRTOSConfig.h`: `configNUMBER_OF_CORES 1`, `configTICK_RATE_HZ 1000`, `configMAX_PRIORITIES 8`, `configMINIMAL_STACK_SIZE 256`, `configTOTAL_HEAP_SIZE (96*1024)`, `configSUPPORT_DYNAMIC_ALLOCATION 1`, `configUSE_MUTEXES 1`, `configUSE_TASK_NOTIFICATIONS 1`, `configCHECK_FOR_STACK_OVERFLOW 2`, `configUSE_MALLOC_FAILED_HOOK 1`, `configUSE_TIMERS 1` (needed by lwIP sys_freertos), `configTIMER_TASK_PRIORITY (configMAX_PRIORITIES-1)`, `configSUPPORT_PICO_SYNC_INTEROP 1`, `configSUPPORT_PICO_TIME_INTEROP 1`, `INCLUDE_vTaskDelay/vTaskDelayUntil/xTaskGetCurrentTaskHandle 1`.
- [ ] **Step 4:** `lwipopts.h`: `NO_SYS 0`, `LWIP_SOCKET 0`, `LWIP_NETCONN 0`, `TCPIP_THREAD_STACKSIZE 1024`, `DEFAULT_THREAD_STACKSIZE 1024`, `TCPIP_MBOX_SIZE 8`, `DEFAULT_RAW_RECVMBOX_SIZE 8`, `DEFAULT_UDP_RECVMBOX_SIZE 8`, `DEFAULT_TCP_RECVMBOX_SIZE 8`, `TCPIP_THREAD_PRIO (configMAX_PRIORITIES-2)`, `LWIP_TIMEVAL_PRIVATE 0`; keep MS2 memory/TCP sizes, raise `TCP_SND_BUF` to `(8*TCP_MSS)` for the clip download.
- [ ] **Step 5:** `CMakeLists.txt`: `set(PICO_BOARD pico_w)`; before `project()` `include(FreeRTOS_Kernel_import.cmake)`; project name `ms03_neural_calibrator`; link `FreeRTOS-Kernel-Heap4`, `pico_cyw43_arch_lwip_sys_freertos`, `hardware_dma` in addition to the MS2 libraries; add `app/*.c` sources as tasks create them; `target_compile_definitions(... NC_HAS_WIFI=1 CYW43_TASK_STACK_SIZE=1024)`.
- [ ] **Step 6:** Temporary `main.c`: `stdio_init_all()`, one task `blink_task` that toggles `CYW43_WL_GPIO_LED_PIN` every 500 ms via `cyw43_arch_gpio_put` after `cyw43_arch_init()` inside the task; `vTaskStartScheduler()`.
- [ ] **Step 7:** Build: `cmake -S . -B build -G "MinGW Makefiles" -DFREERTOS_KERNEL_PATH=C:/VSARM/sdk/pico/FreeRTOS-Kernel -Dpicotool_DIR=<from MS2 CMakeCache>` then `cmake --build build -j4`. Expected: `build/ms03_neural_calibrator.uf2`, no warnings in our files.
- [ ] **Step 8:** Commit `chore: MS3 skeleton with FreeRTOS on pico_w`.

---

### Task 2: Pure game statechart (`game_logic`) with host tests

**Files:**
- Create: `app/game_logic.h`, `app/game_logic.c`, `tests/host/test_runner.h`, `tests/host/test_game_logic.c`, `tests/host/run_tests.sh`

**Interfaces:**
- Produces (exact):

```c
typedef enum { GS_LOCKED, GS_LISTENING, GS_RECOGNISING, GS_WELCOME,
               GS_ADJUST, GS_HOLD, GS_SUCCESS, GS_FAIL } game_state_t;
typedef enum { AI_NONE, AI_CORRECT, AI_WRONG, AI_UNCLEAR } ai_result_t;
typedef enum { MSG_NONE, MSG_WRONG, MSG_UNCLEAR, MSG_AI_OFFLINE,
               MSG_TRY_AGAIN, MSG_SUCCESS } game_msg_t;
typedef enum { LED_OFF, LED_LISTEN, LED_RED, LED_BLUE, LED_GREEN,
               LED_FAIL_FLASH } led_mode_t;

typedef struct {
    uint32_t    now_ms;
    bool        speak;          /* Speak pressed (one-shot)            */
    bool        start;          /* Start (one-shot)                    */
    bool        play_again;     /* PLAY AGAIN after success/fail (one-shot) */
    int8_t      arrow;          /* -1 open, 0 none, +1 close           */
    uint16_t    force_units;
    bool        clip_recorded;  /* audio_task finished (one-shot)      */
    ai_result_t ai_result;      /* verdict arrived (one-shot)          */
} game_inputs_t;

typedef struct {
    bool       start_recording; /* tell audio_task to record           */
    int8_t     servo_dir;       /* -1 open, 0 hold, +1 close           */
    bool       servo_open_fully;
    bool       motor_release;   /* run the reward sequence once        */
    bool       motor_fail;      /* run CCW 5 s once                    */
    led_mode_t led;
    game_msg_t msg;
    uint32_t   hold_left_ms;
} game_outputs_t;

typedef struct { game_state_t state; uint32_t entered_ms; game_msg_t msg; } game_t;

void           game_init(game_t *g, uint32_t now_ms);
game_outputs_t game_step(game_t *g, const game_inputs_t *in);
const char    *game_state_name(game_state_t s);
```

Rules (from the spec): constants come from `config.h` macros `GRIP_TARGET_UNITS 180`, `GRIP_TOL_ENTER 5`, `GRIP_TOL_HOLD 8`, `GRIP_HOLD_TIME_MS 5000`, `FAIL_MOTOR_TIME_MS 5000`, `AI_RESULT_TIMEOUT_MS 10000`, `game_logic.c` includes only `<stdint.h>`, `<stdbool.h>`, `<stdlib.h>` and `config.h` (no SDK headers) so it compiles on the PC. Motor/recording outputs are true only on the step that enters the state.

- [ ] **Step 1: Write the failing tests** in `test_game_logic.c` (each starts from `game_init(&g, 0)` and drives `game_step` with explicit inputs):
  - `test_starts_locked_led_off` → state `GS_LOCKED`, `led == LED_OFF`.
  - `test_speak_starts_recording` → speak at t=100 → state `GS_LISTENING`, `start_recording == true`, `led == LED_LISTEN`; next step without speak → `start_recording == false`.
  - `test_clip_recorded_goes_recognising` → LISTENING + `clip_recorded` → `GS_RECOGNISING`.
  - `test_correct_unlocks` → RECOGNISING + `AI_CORRECT` → `GS_WELCOME`, `msg == MSG_NONE`.
  - `test_wrong_relocks_with_message` → `AI_WRONG` → `GS_LOCKED`, `msg == MSG_WRONG`.
  - `test_unclear_relocks_with_message` → `AI_UNCLEAR` → `GS_LOCKED`, `msg == MSG_UNCLEAR`.
  - `test_recognising_times_out` → RECOGNISING entered at t=1000, step at t=11000 with no result → `GS_LOCKED`, `msg == MSG_AI_OFFLINE`.
  - `test_speak_ignored_outside_locked` → in `GS_WELCOME`, speak → still `GS_WELCOME`, `start_recording == false`.
  - `test_start_enters_adjust_red` → WELCOME + start → `GS_ADJUST`, `led == LED_RED`.
  - `test_start_ignored_outside_welcome` → LOCKED + start → `GS_LOCKED`.
  - `test_arrow_moves_servo_in_adjust` → ADJUST, arrow +1 → `servo_dir == 1`; arrow −1 → `-1`.
  - `test_hold_needs_arrows_released` → ADJUST, force 180, arrow +1 → stays `GS_ADJUST`; arrow 0 → `GS_HOLD`, `led == LED_BLUE`.
  - `test_hold_success_after_5s` → HOLD entered t=2000, force 182 at t=7000 → `GS_SUCCESS`, `motor_release == true` once, `led == LED_GREEN`.
  - `test_hold_tolerates_small_drift` → HOLD, force 187 (within 8) → stays `GS_HOLD`.
  - `test_hold_fails_outside_tolerance` → HOLD, force 189 → `GS_FAIL`, `motor_fail == true` once, `led == LED_FAIL_FLASH`.
  - `test_fail_opens_after_5s_and_waits` → FAIL entered t=0, step t=5000 → still `GS_FAIL`, `servo_open_fully == true` once, `msg == MSG_TRY_AGAIN`.
  - `test_play_again_ignored_during_fail_sequence` → FAIL entered t=0, play_again at t=2000 → still `GS_FAIL`.
  - `test_play_again_after_fail_relocks` → FAIL, t=5000 passed, play_again → `GS_LOCKED`, `msg == MSG_NONE`, `led == LED_OFF`.
  - `test_success_waits_for_play_again` → SUCCESS entered t=0, step t=10000 → still `GS_SUCCESS`; play_again → `GS_LOCKED`.
  - `test_hold_left_counts_down` → HOLD entered t=0, step t=2000 → `hold_left_ms == 3000`.
- [ ] **Step 2:** `run_tests.sh`: `gcc -std=c11 -Wall -Wextra -I../../app -I../.. -o /tmp/t_game test_game_logic.c ../../app/game_logic.c && /tmp/t_game`. Run it. Expected: compile error (no `game_logic.c`).
- [ ] **Step 3:** Implement `game_init`, `game_step`, `game_state_name` in `app/game_logic.c` as a `switch` on `g->state`; a helper `enter(g, state, now)` sets `state`, `entered_ms` and lets the step mark one-shot outputs.
- [ ] **Step 4:** Run `bash tests/host/run_tests.sh`. Expected: `20 passed, 0 failed`.
- [ ] **Step 5:** Commit `feat: game statechart as pure, host-tested module`.

---

### Task 3: WAV packing and 24→16-bit conversion (`wav`) with host tests

**Files:**
- Create: `app/wav.h`, `app/wav.c`, `tests/host/test_wav.c`; Modify: `tests/host/run_tests.sh`

**Interfaces:**
- Produces:

```c
#define WAV_HEADER_BYTES 44
void    wav_write_header(uint8_t out[WAV_HEADER_BYTES],
                         uint32_t sample_rate, uint32_t num_samples); /* mono, 16-bit PCM */
int16_t wav_pcm16_from_i2s(uint32_t fifo_word);  /* INMP441 FIFO word -> 16-bit sample */
```
`wav_pcm16_from_i2s`: sample24 = `((int32_t)(word << 1)) >> 8` (same as MS2 `mic.c`), result = `sample24 >> MIC_PCM_SHIFT` saturated to int16 (`MIC_PCM_SHIFT` in `config.h`, default 6 = ×4 gain over plain 16-bit, tuned in Task 9).

- [ ] **Step 1: Write the failing tests:** `test_header_magic` (bytes 0–3 `"RIFF"`, 8–11 `"WAVE"`, 36–39 `"data"`); `test_header_sizes` (16 kHz, 40 000 samples → bytes 4–7 little-endian 80 036, 40–43 = 80 000, 24–27 = 16000, 28–31 = 32000, 22–23 = 1, 34–35 = 16); `test_pcm_positive` (sample24 = 0x001000 placed at bits 30..7 → expected `0x1000 >> MIC_PCM_SHIFT`); `test_pcm_negative` (sample24 = −4096 → −4096 >> shift); `test_pcm_saturates` (sample24 = 0x7FFFFF → 32767; 0x800000 → −32768).
- [ ] **Step 2:** Add to `run_tests.sh`; run. Expected: link error.
- [ ] **Step 3:** Implement `app/wav.c` (little-endian writes with a `put_u32/put_u16` helper).
- [ ] **Step 4:** Run. Expected: all game and wav tests pass.
- [ ] **Step 5:** Commit `feat: WAV header and I2S sample conversion`.

---

### Task 4: IPC layer and the sensor, actuator, display and control tasks

**Files:**
- Create: `app/app_ipc.h`, `app/app_ipc.c`, `app/sensor_task.c`, `app/actuator_task.c`, `app/display_task.c`, `app/control_task.c`
- Modify: `main.c`, `config.h`, `CMakeLists.txt`

**Interfaces:**
- Consumes: `game_logic.h` (Task 2), MS2 drivers.
- Produces (`app_ipc.h`):

```c
typedef enum { EV_SPEAK, EV_START, EV_PLAY_AGAIN, EV_ARROW, EV_CLIP_RECORDED, EV_AI_RESULT } app_event_type_t;
typedef struct { app_event_type_t type; int8_t arrow; ai_result_t ai; char heard[24]; } app_event_t;

typedef enum { CMD_SERVO_DIR, CMD_SERVO_OPEN, CMD_MOTOR_RELEASE, CMD_MOTOR_FAIL, CMD_LED } act_cmd_type_t;
typedef struct { act_cmd_type_t type; int8_t dir; led_mode_t led; } act_cmd_t;

typedef struct {                  /* snapshot shown by web + LCD */
    game_state_t state; game_msg_t msg; uint16_t units; float servo_deg;
    uint32_t hold_left_ms; bool ai_online; char heard[24];
} app_status_t;

extern QueueHandle_t      g_event_queue;     /* 16 x app_event_t  */
extern QueueHandle_t      g_force_mailbox;   /* 1 x uint16_t, xQueueOverwrite */
extern QueueHandle_t      g_actuator_queue;  /* 8 x act_cmd_t     */
extern EventGroupHandle_t g_audio_events;    /* AUDIO_REC_REQ, AUDIO_CLIP_READY, AUDIO_CLIP_TAKEN */
void app_ipc_init(void);
void app_status_get(app_status_t *out);      /* copies under status mutex */
void app_status_update(const app_status_t *in);
bool app_post_event(const app_event_t *ev);  /* non-blocking send */
void app_log(const char *fmt, ...);          /* printf under print mutex */
void sensor_task(void *arg);  void actuator_task(void *arg);
void display_task(void *arg); void control_task(void *arg);
```

Task table (spec §6.2): control prio 4 / 20 ms / 1024 words; sensor 3 / 20 ms / 512; actuator 3 / 30 ms / 512; display 1 / 200 ms / 768. Devices are owned by exactly one task (servo, motor, LED → actuator; FSR → sensor; LCD → display). Actuator motor sequences use `vTaskDelay` steps and ignore further motor commands until done. Control builds `game_inputs_t` from drained events + `xQueuePeek(g_force_mailbox)`, calls `game_step`, sends only *changed* outputs as commands, and publishes `app_status_t`.

- [ ] **Step 1:** Add MS3 values to `config.h` (all from Global Constraints; `MIC_PCM_SHIFT 6`, `CLIP_SAMPLES 40000`, `AI_ONLINE_TIMEOUT_MS 3000`, `AI_RESULT_TIMEOUT_MS 10000`, `RIDDLE_ANSWER "echo"`).
- [ ] **Step 2:** Implement `app_ipc.c` (create the 3 queues, event group, status + print mutexes; `configASSERT` each).
- [ ] **Step 3:** Implement the four tasks and `main.c` (init drivers, `app_ipc_init`, `xTaskCreate` with the table's values, scheduler). Serial key `u`/`x`/`?` posts `EV_AI_RESULT` correct/wrong/unclear for bench testing before the laptop exists.
- [ ] **Step 4:** Build. Expected: no errors/warnings; `arm-none-eabi-size` shows `.bss + heap` < 230 KB.
- [ ] **Step 5:** Commit `feat: RTOS tasks and IPC around the game statechart`.

---

### Task 5: DMA voice recording (`audio_task`)

**Files:**
- Modify: `drivers/mic.h`, `drivers/mic.c`
- Create: `app/audio_task.c`

**Interfaces:**
- Consumes: `wav_pcm16_from_i2s`, `wav_write_header` (Task 3); `g_audio_events`, `app_post_event` (Task 4).
- Produces:

```c
/* mic.h additions */
typedef void (*mic_block_cb_t)(const uint32_t *words, size_t n, void *ctx); /* called from audio_task, not ISR */
void mic_dma_start(mic_t *m, uint32_t *ping, uint32_t *pong, size_t block_words);
void mic_dma_stop(mic_t *m);
/* audio_task.c */
void audio_task(void *arg);
const uint8_t *audio_clip_data(void);   /* WAV header + samples, valid while AUDIO_CLIP_READY */
size_t         audio_clip_bytes(void);   /* 44 + 2*CLIP_SAMPLES */
```
Approach: two DMA channels read the PIO RX FIFO (`DREQ` of the mic state machine) into two 256-word buffers, each chaining to the other (ping-pong). The DMA IRQ handler only resets the finished channel's write address and calls `vTaskNotifyGiveFromISR` (+ which buffer) → `audio_task` converts the 256 words with `wav_pcm16_from_i2s` into the clip, until `CLIP_SAMPLES`. The PIO program is unchanged (its `push noblock` keeps the mic clock alive between recordings). Flow: wait `AUDIO_REC_REQ` → clear `AUDIO_CLIP_READY` → record → write header → set `AUDIO_CLIP_READY` → post `EV_CLIP_RECORDED`.

- [ ] **Step 1:** Implement `mic_dma_start/stop` and the IRQ handler (DMA_IRQ_0, priority default).
- [ ] **Step 2:** Implement `audio_task` (prio 2, 1024 words) and register it in `main.c`; `control_task` sets `AUDIO_REC_REQ` when `start_recording` is true.
- [ ] **Step 3:** Build. Expected: success; map shows the 80 044-byte clip buffer in `.bss`.
- [ ] **Step 4:** Commit `feat: DMA ping-pong voice recording into a WAV clip`.

---

### Task 6: Web server on FreeRTOS + Speak / clip / AI endpoints

**Files:**
- Modify: `net/web_server.h`, `net/web_server.c`, `net/web_page.h`
- Modify: `app/control_task.c` (ai_online bookkeeping)

**Interfaces:**
- Consumes: `app_post_event`, `app_status_get`, `audio_clip_data/bytes`, `g_audio_events`.
- Produces: `bool web_init(const char *ssid, const char *password, const char *riddle);` (no more polling getters – every browser action becomes an `app_event_t`), and `uint32_t web_last_ai_poll_ms(void);`.

Endpoints: `GET /` page; `GET /status` JSON from `app_status_get` adding `"listening"`, `"ai_online"`, `"heard"`, `"msg"`; `GET /cmd?a=close|open|stop|start|speak|again`; `GET /ai/clip` → if `AUDIO_CLIP_READY`: `200 audio/wav` streamed in `tcp_sndbuf`-sized chunks from the `tcp_sent` callback, then set `AUDIO_CLIP_TAKEN` and clear `AUDIO_CLIP_READY`; else `204`; every `/ai/clip` request records `web_last_ai_poll_ms`; `GET /ai/result?r=correct|wrong|unclear&text=<url-encoded>` → posts `EV_AI_RESULT`. Arrow safety: a FreeRTOS software timer (300 ms, restarted by each `close/open` command) posts `EV_ARROW` with 0 on expiry. All lwIP calls from non-lwIP tasks wrapped in `cyw43_arch_lwip_begin/end`.

Page changes: locked screen gets a **🎤 Speak** button (disabled while listening/recognising), "Listening…", "Thinking…", "Wrong answer", "Didn't catch that – try again", "AI offline – start riddle_ai.py"; shows `heard` text.

- [ ] **Step 1:** Rework `web_server.c` per the above; remove the old getter/publish API.
- [ ] **Step 2:** Update `web_page.h` (Speak button → `cmd('speak')`; message mapping from `msg`).
- [ ] **Step 3:** Build. Expected: success.
- [ ] **Step 4:** Commit `feat: web server on FreeRTOS with Speak and AI endpoints`.

---

### Task 7: Laptop AI program (`riddle_ai.py`) with pytest

**Files:**
- Create: `laptop/decide.py`, `laptop/test_decide.py`, `laptop/riddle_ai.py`, `laptop/requirements.txt`, `laptop/README.md`

**Interfaces:**
- Produces:

```python
def clip_rms(pcm16: bytes) -> float
def decide(vosk_result: dict, rms: float, answer: str = "echo",
           min_conf: float = 0.6, speech_rms: float = 500.0) -> tuple[str, str]
    # returns (verdict, heard_text); verdict in {"correct", "wrong", "unclear"}
```
Rules: `rms < speech_rms` → `("unclear", "")`; any word == answer with `conf >= min_conf` → `("correct", answer)`; answer present with lower conf → `("unclear", answer)`; otherwise (only `[unk]` or other words with speech energy) → `("wrong", text)`. Vosk recognizer uses grammar `["echo", "[unk]"]` and `SetWords(True)`.

`riddle_ai.py`: loads `laptop/model/vosk-model-small-en-us-0.15`; loop every 0.3 s `GET http://192.168.4.1/ai/clip` (timeout 2 s); on 200 parse WAV with `wave`, compute rms, run Vosk, `decide`, then `GET /ai/result?r=<verdict>&text=<heard>`; prints `heard: ... -> verdict`; flag `--save-clips` writes each WAV to `laptop/clips/clip_<n>.wav` for listening; on connection errors prints "Pico not reachable – is the laptop on NeuralCalibrator-74?" and retries.

- [ ] **Step 1: Write the failing tests:** `test_quiet_clip_is_unclear` (rms 100, result text "echo" conf 0.9 → unclear); `test_echo_confident_is_correct` (rms 2000, words `[{"word":"echo","conf":0.92}]` → `("correct","echo")`); `test_echo_low_conf_is_unclear` (conf 0.4 → unclear); `test_unk_with_speech_energy_is_wrong` (rms 2000, text "[unk]" → wrong); `test_empty_text_loud_is_wrong` (rms 2000, text "" → wrong); `test_clip_rms` (bytes of int16 [3, -4] → 3.5355 ± 1e-3).
- [ ] **Step 2:** `py -3.9 -m venv laptop/.venv`; `laptop/.venv/Scripts/pip install -r laptop/requirements.txt` (`vosk==0.3.45`, `requests`, `pytest`). Run `laptop/.venv/Scripts/pytest laptop -q`. Expected: fail (no `decide`).
- [ ] **Step 3:** Implement `decide.py`.
- [ ] **Step 4:** Run pytest. Expected: `6 passed`.
- [ ] **Step 5:** Implement `riddle_ai.py`; download and unzip `https://alphacephei.com/vosk/models/vosk-model-small-en-us-0.15.zip` into `laptop/model/` (while the laptop has internet). Smoke test: run it with the Pico absent → prints the "not reachable" message every few seconds, no crash.
- [ ] **Step 6:** `laptop/README.md`: setup (venv, model), run order (join Wi-Fi, run script, open page), troubleshooting.
- [ ] **Step 7:** Commit `feat: laptop riddle recogniser (Vosk, offline)`.

---

### Task 8: MS3 statechart with graphs

**Files:**
- Create: `Blink/MS_03/build_MS_03_diagram.m` (from `MS_02/build_MS_02_diagram.m`)

**Interfaces:** model `MS_03_Team_74_Diagram`; states and events match `game_logic` (LOCKED, LISTENING, RECOGNISING, WELCOME, ADJUST, HOLD, SUCCESS, FAIL; events SPEAK, CLIP_RECORDED, AI_CORRECT/WRONG/UNCLEAR, START, IN_ZONE, WIN, LOSE, RESET) with the four parallel regions kept.

- [ ] **Step 1:** Update the generator: Controller region gains LISTENING/RECOGNISING with `after(10,sec)` timeout; inputs from Signal Builder-style `From Workspace` timeseries (speak pulse at 1 s, AI correct at 4 s, start at 6 s, arrow close 7–9 s, force ramp to 180 by 9 s and held) so a run walks the success path; outputs to a **Scope** with 3 inputs (led, servo_deg, motor) and signal logging on.
- [ ] **Step 2:** Run in MATLAB Online (user). Expected: chart opens, simulation runs 25 s, Scope shows LED 1→2→3, servo ramp, motor pulse.
- [ ] **Step 3:** Commit `feat: MS3 statechart generator with scope graphs`.

---

### Task 9: Hardware bring-up and tuning (needs a data USB-C cable)

**Files:** Modify `config.h` values only (`MIC_PCM_SHIFT`, `FSR_RAW_ZERO`, `speech_rms` default in `decide.py`).

- [ ] **Step 1:** Flash Task 1 build; LED on the Pico W blinks → Wi-Fi chip works on the clone.
- [ ] **Step 2:** Flash full build; phone sees `NeuralCalibrator-74`; page loads at `192.168.4.1`.
- [ ] **Step 3:** Laptop joins the AP; `riddle_ai.py` running; press Speak, say "echo" → page unlocks. Save one clip (`--save-clips` flag) and play it to check loudness; adjust `MIC_PCM_SHIFT` so speech peaks reach roughly a third of full scale.
- [ ] **Step 4:** Edge checks from Review Focus: stop `riddle_ai.py` → "AI offline" within 10 s; silence → "Didn't catch that"; say "hello" → "Wrong answer"; close the browser while holding Close → servo stops.
- [ ] **Step 5:** Full game: Start → red; close until meter in zone → blue → 5 s → green + coin; squeeze harder in hold → flash + CCW 5 s + open + TRY AGAIN.
- [ ] **Step 6:** Commit `chore: tuning from hardware bring-up`.

---

### Task 10: Documentation and submission package

**Files:**
- Modify: `MS_03_Team_74_Code/README.md`; Create: `Blink/MS_03/MS_03_Prompts.txt`

- [ ] **Step 1:** README: wiring table, task table with priority/period/stack and justification, IPC diagram, build + flash, laptop setup, how to play, edge cases.
- [ ] **Step 2:** Prompts file: only the user's prompts.
- [ ] **Step 3:** Commit `docs: MS3 README and prompts`.
