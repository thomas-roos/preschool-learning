#!/usr/bin/env python3
"""Speaks all texts with Piper and writes data/LANGUAGE/audio/*.ogg.

  tools/speech.py LANGUAGE VOICE.onnx [CLIP...]     needs piper-tts >= 1.9 and ffmpeg

Own recordings: put them in data/LANGUAGE/audio under the same name (ogg, 22050 Hz, mono).
This script only writes files that do not exist yet.
"""
import math
import pathlib
import struct
import subprocess
import sys
import wave

ROOT = pathlib.Path(__file__).resolve().parent.parent
DATA = ROOT / "data" / sys.argv[1]
OUT = DATA / "audio"
FX = ROOT / "data/fx"
RATE = 22050


def rows(name):
    for line in (DATA / name).read_text().splitlines():
        if line and not line.startswith("#"):
            yield line.split("|")


def texts():
    clips = dict(rows("texts.txt"))
    items = list(rows("items.txt"))
    sounds = [i[4] for i in items]
    for name, _, word, syllables, sound, rhyme, _, plural in items:
        # A single short word sounds unclear, with the article it is fine in German
        article, word = word.split(" ", 1)
        clips[f"word-{name}"] = clips.get("word-*", f"{article.capitalize()} {{}}.").replace("{}", word)
        for kind, used, text in (("syllable", True, word), ("rhyme", rhyme != "-", word),
                                 ("sound", sounds.count(sound) > 1, word), ("count", plural != "-", plural)):
            if used:
                clips[f"{kind}-{name}"] = clips[f"{kind}-*"].replace("{}", text)
    return {name: text for name, text in clips.items() if not name.endswith("-*")}


def encode(pcm, file, filters):
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "s16le", "-ar", str(RATE), "-ac", "1", "-i", "-",
                    "-af", filters, "-ar", str(RATE), "-c:a", "libvorbis", "-q:a", "3", "-map_metadata", "-1",
                    "-fflags", "+bitexact", "-flags:a", "+bitexact", file], input=pcm, check=True)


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

    voice = PiperVoice.load(sys.argv[2])
    # A little slower than normal, for children
    config = SynthesisConfig(length_scale=1.15, noise_scale=0.5, noise_w_scale=0.333)
    OUT.mkdir(exist_ok=True)
    for name, text in texts().items():
        if (sys.argv[3:] and name not in sys.argv[3:]) or (OUT / f"{name}.ogg").exists():
            continue
        pcm = b"".join(c.audio_int16_bytes for c in voice.synthesize(text, config))
        encode(pcm, OUT / f"{name}.ogg", "loudnorm=I=-17:TP=-2,apad=pad_dur=0.1")
    for name, notes, length in (("right", [(0, 784), (0.1, 1047), (0.2, 1319)], 0.9),
                                ("wrong", [(0, 262), (0.15, 220)], 0.6),
                                ("pop", [(0, 880)], 0.25),
                                ("done", [(0, 523), (0.15, 659), (0.3, 784), (0.45, 1047), (0.6, 1319)], 1.6)):
        if not (FX / f"{name}.ogg").exists():
            encode(tones(notes, length), FX / f"{name}.ogg", "anull")


main()
