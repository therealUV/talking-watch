"""Synthesise the sound effects (original, generated from scratch: no samples, no service).

    .venv/bin/python scripts/make_sfx.py      -> device/sfx/tada.mp3

tada: a short pick-up chord and a long, bright major chord (brass-like additive synthesis
with a little vibrato), with a sparkle of high bell notes on top.
"""
import subprocess
import tempfile
import wave
from pathlib import Path

import numpy as np

SR = 22050  # same as the voice clips
OUT = Path(__file__).resolve().parent.parent / "device" / "sfx"


def note(freq, dur, attack=0.012, release=0.25, harmonics=(1, .55, .38, .22, .12, .07), vib=0.0):
    t = np.arange(int(dur * SR)) / SR
    f = freq * (1 + vib * np.sin(2 * np.pi * 5.5 * t) * np.clip(t / 0.3, 0, 1))
    phase = 2 * np.pi * np.cumsum(f) / SR
    y = sum(a * np.sin(k * phase) for k, a in enumerate(harmonics, 1))
    env = np.minimum(1, t / attack) * np.clip((dur - t) / release, 0, 1)
    return y * env


def bell(freq, dur):
    t = np.arange(int(dur * SR)) / SR
    y = np.sin(2 * np.pi * freq * t) + .4 * np.sin(2 * np.pi * freq * 2.76 * t)
    return y * np.exp(-t * 7) * np.minimum(1, t / 0.003)


def mix(track, sig, at):
    i = int(at * SR)
    track[i:i + len(sig)] += sig[:len(track) - i]


def tada():
    total = 1.6
    tr = np.zeros(int(total * SR))
    C5, E5, G5, C6 = 523.25, 659.25, 783.99, 1046.5
    for f in (C5, E5, G5):  # "ta"
        mix(tr, note(f, 0.13, release=0.05), 0.0)
    for f in (C5, E5, G5, C6):  # "daaa"
        mix(tr, note(f, 1.25, release=0.6, vib=0.006), 0.17)
    for i, f in enumerate((2093.0, 2637.0, 3136.0, 4186.0)):  # sparkle
        mix(tr, 0.35 * bell(f, 0.5), 0.22 + i * 0.07)
    tr /= np.max(np.abs(tr))
    return tr * 0.9


def write_mp3(sig, path):
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as d:
        wav = Path(d) / "x.wav"
        with wave.open(str(wav), "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(SR)
            w.writeframes((sig * 32767).astype("<i2").tobytes())
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(wav), "-ac", "1", "-ar", str(SR),
                        "-b:a", "48k", str(path)], check=True)


if __name__ == "__main__":
    write_mp3(tada(), OUT / "tada.mp3")
    print("wrote", OUT / "tada.mp3")
