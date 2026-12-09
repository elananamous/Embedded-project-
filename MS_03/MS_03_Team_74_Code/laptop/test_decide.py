"""Unit tests for decide.py - how a Vosk result becomes correct / wrong / unclear."""
import struct

import pytest

from decide import clip_rms, decide

LOUD, QUIET = 2000.0, 100.0


def words(*pairs):
    """Vosk result with per-word confidences, e.g. words(("echo", 0.9))."""
    return {"text": " ".join(w for w, _ in pairs),
            "result": [{"word": w, "conf": c} for w, c in pairs]}


def test_quiet_clip_is_unclear():
    # Even if the model "heard" echo in the noise, silence is never an answer.
    assert decide(words(("echo", 0.9)), QUIET) == ("unclear", "")


def test_echo_confident_is_correct():
    assert decide(words(("echo", 0.92)), LOUD) == ("correct", "echo")


def test_echo_low_conf_is_unclear():
    assert decide(words(("echo", 0.4)), LOUD) == ("unclear", "echo")


def test_unk_with_speech_energy_is_wrong():
    assert decide({"text": "[unk]"}, LOUD) == ("wrong", "[unk]")


def test_empty_text_loud_is_wrong():
    assert decide({"text": ""}, LOUD) == ("wrong", "")


def test_clip_rms():
    pcm = struct.pack("<2h", 3, -4)
    assert clip_rms(pcm) == pytest.approx(3.5355, abs=1e-3)
