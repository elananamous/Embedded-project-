"""
riddle_ai.py - the AI twist: recognise the spoken riddle answer.

Runs on the laptop (the MS3 brief: "AI models must run on your laptop").
The laptop joins the Pico W's Wi-Fi "NeuralCalibrator-74"; then this program:
  1. asks the Pico every 0.3 s for a new voice clip:  GET /ai/clip
     (200 + a .wav file after someone pressed Speak, otherwise 204)
  2. runs Vosk, an offline speech-recognition model, on the clip, limited to
     the answer word so it is fast and reliable,
  3. decides correct / wrong / unclear (decide.py),
  4. sends the verdict back:  GET /ai/result?r=<verdict>&text=<heard>
The Pico's state machine then unlocks the page or shows the message.

Run:   .venv\\Scripts\\python riddle_ai.py [--save-clips] [--pico 192.168.4.1]
"""
import argparse
import io
import json
import time
import wave
from pathlib import Path

import requests
from vosk import KaldiRecognizer, Model, SetLogLevel

from decide import ANSWER, clip_rms, decide

HERE = Path(__file__).resolve().parent
MODEL_DIR = HERE / "model" / "vosk-model-small-en-us-0.15"
CLIPS_DIR = HERE / "clips"
POLL_S = 0.3


def recognise(model: Model, wav_bytes: bytes) -> tuple:
    """Return (vosk_result_dict, rms) for one WAV clip."""
    with wave.open(io.BytesIO(wav_bytes), "rb") as w:
        rate = w.getframerate()
        pcm = w.readframes(w.getnframes())
    # Only listen for the answer; anything else becomes "[unk]".
    rec = KaldiRecognizer(model, rate, json.dumps([ANSWER, "[unk]"]))
    rec.SetWords(True)
    rec.AcceptWaveform(pcm)
    return json.loads(rec.FinalResult()), clip_rms(pcm)


def main() -> None:
    ap = argparse.ArgumentParser(description="Neural Calibrator riddle recogniser")
    ap.add_argument("--pico", default="192.168.4.1", help="Pico W address")
    ap.add_argument("--save-clips", action="store_true", help="keep every clip in laptop/clips/")
    args = ap.parse_args()
    base = "http://" + args.pico

    if not MODEL_DIR.exists():
        raise SystemExit("Speech model missing: unzip vosk-model-small-en-us-0.15 into " + str(MODEL_DIR.parent))
    SetLogLevel(-1)
    model = Model(str(MODEL_DIR))
    print("Model loaded. Waiting for clips from %s (answer: '%s')" % (base, ANSWER))

    n_clip, reachable = 0, None
    while True:
        try:
            r = requests.get(base + "/ai/clip", timeout=5)
            if reachable is not True:
                print("Connected to the Pico.")
                reachable = True
        except requests.RequestException:
            if reachable is not False:
                print("Pico not reachable - is the laptop on Wi-Fi 'NeuralCalibrator-74'? Retrying...")
                reachable = False
            time.sleep(2)
            continue

        if r.status_code == 200 and r.content:
            n_clip += 1
            if args.save_clips:
                CLIPS_DIR.mkdir(exist_ok=True)
                (CLIPS_DIR / ("clip_%03d.wav" % n_clip)).write_bytes(r.content)
            try:
                result, rms = recognise(model, r.content)
                verdict, heard = decide(result, rms)
            except (wave.Error, EOFError) as e:          # broken download: let the player retry
                print("Clip %d unreadable (%s)" % (n_clip, e))
                verdict, heard = "unclear", ""
                rms = 0.0
                result = {}
            print("clip %d: loudness %.0f, heard '%s' -> %s" % (n_clip, rms, result.get("text", ""), verdict))
            try:
                requests.get(base + "/ai/result", params={"r": verdict, "text": heard}, timeout=5)
            except requests.RequestException:
                print("Could not send the verdict to the Pico")
        time.sleep(POLL_S)


if __name__ == "__main__":
    main()
