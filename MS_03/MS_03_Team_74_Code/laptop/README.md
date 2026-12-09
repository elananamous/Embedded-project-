# Laptop AI: riddle recogniser

The AI twist of the Neural Calibrator. The station's INMP441 microphone records
the spoken answer; this program on the laptop downloads the clip over Wi-Fi,
recognises the word with **Vosk** (an offline speech-recognition model) and
sends the verdict back to the Pico W, whose state machine unlocks the page.

## One-time setup (needs internet)

From this `laptop` folder, in PowerShell:

```powershell
py -3.9 -m venv .venv
.\.venv\Scripts\pip.exe install -r requirements.txt
```

Download the English model (~40 MB) and unzip it into `laptop\model\`:
https://alphacephei.com/vosk/models/vosk-model-small-en-us-0.15.zip
so that `laptop\model\vosk-model-small-en-us-0.15\` exists.

## Running the station

1. Power the Pico W. It creates the Wi-Fi network **NeuralCalibrator-74**
   (password **crystal74**).
2. Connect the laptop to that network. (The laptop has no internet while
   connected; the model works offline.)
3. Start the recogniser: `.\.venv\Scripts\python.exe riddle_ai.py`
   It prints `Connected to the Pico.` Leave it running.
4. Open **http://192.168.4.1** on the laptop or a phone on the same network.
   The page shows "AI online" in the station monitor.
5. Press **Speak** and say **"echo"** into the station's microphone.

Each clip prints a line such as `clip 3: loudness 1450, heard 'echo' -> correct`.

## Options

- `--save-clips`: keep every clip in `laptop\clips\` to listen to it. Use this to tune
  the microphone volume (`MIC_PCM_SHIFT` in `config.h`) and `SPEECH_RMS` in
  `decide.py`.
- `--pico <address>`: a different Pico address (default 192.168.4.1).

## How it decides (`decide.py`)

| Clip | Verdict |
|---|---|
| Too quiet (loudness below `SPEECH_RMS`) | `unclear`: "Didn't catch that" |
| "echo" heard with confidence ≥ 0.6 | `correct`: page unlocks |
| "echo" heard but unsure | `unclear` |
| Other speech | `wrong`: "Wrong answer" |

The model listens only for the answer word (a "grammar" of `echo` + `[unk]`),
which makes it fast and avoids false matches.

## Tests

`.\.venv\Scripts\python.exe -m pytest -q` runs the decision rules plus a real speech
test (Windows text-to-speech clips in `test_audio\`: "echo" → correct,
"hello" → wrong, silence → unclear).
