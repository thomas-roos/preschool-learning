#!/usr/bin/env python3
"""Speaks all texts with Piper and writes data/audio/*.ogg.

  tools/speech.py VOICE.onnx [CLIP...]     needs piper-tts >= 1.9 and ffmpeg

Own recordings: put them in data/audio under the same name (ogg, 22050 Hz, mono).
This script only writes files that do not exist yet.
"""
import math
import pathlib
import struct
import subprocess
import sys
import wave

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "data/audio"
RATE = 22050


def rows(name):
    for line in (ROOT / "data" / name).read_text().splitlines():
        if line and not line.startswith("#"):
            yield line.split("|")


def texts():
    clips = dict(rows("texts.txt"))
    items = list(rows("items.txt"))
    sounds = [i[4] for i in items]
    for name, _, word, syllables, sound, rhyme, _, plural in items:
        # A single short word sounds unclear, with the article it is fine
        clips[f"word-{name}"] = f"{word[0].upper()}{word[1:]}."
        word = word.split()[1]
        clips[f"syllable-{name}"] = f"Klatsche mit: {word}. Wie viele Silben hat das Wort?"
        if rhyme != "-":
            clips[f"rhyme-{name}"] = f"Welches Wort reimt sich auf {word}?"
        if sounds.count(sound) > 1:
            clips[f"sound-{name}"] = f"Was fängt genauso an wie {word}?"
        if plural != "-":
            clips[f"count-{name}"] = f"Wie viele {plural} zählst du?"
    return clips


def encode(pcm, name, filters):
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "s16le", "-ar", str(RATE), "-ac", "1", "-i", "-",
                    "-af", filters, "-ar", str(RATE), "-c:a", "libvorbis", "-q:a", "3", "-map_metadata", "-1",
                    "-fflags", "+bitexact", "-flags:a", "+bitexact", OUT / f"{name}.ogg"], input=pcm, check=True)


def tones(notes, length):
    """Notes like a small bell: (start in seconds, frequency)."""
    out = []
    for i in range(int(RATE * length)):
        t = i / RATE
        out.append(sum(math.sin(2 * math.pi * f * (t - s)) * math.exp(-6 * (t - s)) for s, f in notes if t >= s))
    top = max(map(abs, out))
    return struct.pack(f"<{len(out)}h", *(int(v / top * 14000) for v in out))


def main():
    from piper_tts import PiperVoice, SynthesisConfig

    voice = PiperVoice.load(sys.argv[1])
    # A little slower than normal, for children
    config = SynthesisConfig(length_scale=1.15, noise_scale=0.5, noise_w_scale=0.333)
    OUT.mkdir(exist_ok=True)
    for name, text in texts().items():
        if (sys.argv[2:] and name not in sys.argv[2:]) or (OUT / f"{name}.ogg").exists():
            continue
        pcm = b"".join(c.audio_int16_bytes for c in voice.synthesize(text, config))
        encode(pcm, name, "loudnorm=I=-17:TP=-2,apad=pad_dur=0.1")
    for name, notes, length in (("fx-right", [(0, 784), (0.1, 1047), (0.2, 1319)], 0.9),
                                ("fx-wrong", [(0, 262), (0.15, 220)], 0.6),
                                ("fx-done", [(0, 523), (0.15, 659), (0.3, 784), (0.45, 1047), (0.6, 1319)], 1.6)):
        if not (OUT / f"{name}.ogg").exists():
            encode(tones(notes, length), name, "anull")


main()
