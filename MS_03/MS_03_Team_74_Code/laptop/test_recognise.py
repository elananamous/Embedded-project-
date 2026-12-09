"""
End-to-end test of the AI: real speech (Windows text-to-speech, 16 kHz mono,
like the Pico's clips) through Vosk and decide(). Skipped if the model or the
test clips are missing.
"""
import io
import struct
import wave
from pathlib import Path

import pytest

HERE = Path(__file__).resolve().parent
AUDIO = HERE / "test_audio"
riddle_ai = pytest.importorskip("riddle_ai")
from decide import decide  # noqa: E402

pytestmark = pytest.mark.skipif(not riddle_ai.MODEL_DIR.exists() or not AUDIO.exists(),
                                reason="speech model or test clips missing")


@pytest.fixture(scope="module")
def model():
    riddle_ai.SetLogLevel(-1)
    return riddle_ai.Model(str(riddle_ai.MODEL_DIR))


def verdict_for(model, wav_bytes):
    result, rms = riddle_ai.recognise(model, wav_bytes)
    return decide(result, rms)[0]


def silent_wav(seconds=2.5, rate=16000):
    buf = io.BytesIO()
    with wave.open(buf, "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate)
        w.writeframes(struct.pack("<h", 0) * int(seconds * rate))
    return buf.getvalue()


def test_spoken_echo_is_correct(model):
    assert verdict_for(model, (AUDIO / "echo.wav").read_bytes()) == "correct"


def test_spoken_hello_is_wrong(model):
    assert verdict_for(model, (AUDIO / "hello.wav").read_bytes()) == "wrong"


def test_silence_is_unclear(model):
    assert verdict_for(model, silent_wav()) == "unclear"
