"""
decide.py - turn a speech-recognition result into the station's verdict.

Kept separate from riddle_ai.py (no network, no model) so it can be unit-tested.

Verdicts sent to the Pico:
  correct  - the answer word was heard clearly
  wrong    - someone spoke, but not the answer
  unclear  - silence / noise, or the answer but too unsure to accept
"""
import math
import struct

ANSWER = "echo"          # must match the riddle on the Pico (config.h WEB_RIDDLE)
MIN_CONF = 0.6           # Vosk word confidence needed to accept the answer
SPEECH_RMS = 250.0       # below this the clip is treated as silence (lowered after the first real-mic test)


def clip_rms(pcm16: bytes) -> float:
    """Loudness of 16-bit little-endian mono samples (root mean square)."""
    n = len(pcm16) // 2
    if n == 0:
        return 0.0
    samples = struct.unpack("<%dh" % n, pcm16[: 2 * n])
    return math.sqrt(sum(s * s for s in samples) / n)


def decide(vosk_result: dict, rms: float, answer: str = ANSWER,
           min_conf: float = MIN_CONF, speech_rms: float = SPEECH_RMS) -> tuple:
    """Return (verdict, heard_text) from a Vosk FinalResult and the clip loudness."""
    if rms < speech_rms:
        return "unclear", ""                       # nobody really spoke
    text = vosk_result.get("text", "").strip()
    for word in vosk_result.get("result", []):
        if word.get("word") == answer:
            if word.get("conf", 0.0) >= min_conf:
                return "correct", answer
            return "unclear", answer               # sounded like it, not sure enough
    return "wrong", text                           # speech, but not the answer
