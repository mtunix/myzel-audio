"""prepare.py <LibriSpeech folder> <VocalSet folder> <out> [--minutes M] [--part K/N]

Training clips: up to 9 s as recorded, and two copies sung by other voices at other times, as prepared frames with the
copies' lateness. Run several parts at once, then train.py on <out>."""

import argparse
import glob
import os
import time
import zlib

import numpy as np
import soundfile
from scipy.signal import resample_poly

import voices
from model import mel, prepared

RATE = 16000
HELD_OUT = ("female2", "female8", "male3", "male9")  # VocalSet singers kept for testing, as is every "row" excerpt

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("speech")
parser.add_argument("song")
parser.add_argument("out")
parser.add_argument("--minutes", type=float, default=50)
parser.add_argument("--part", default="0/1")
options = parser.parse_args()
part, parts = map(int, options.part.split("/"))
os.makedirs(options.out, exist_ok=True)

spoken = sorted(glob.glob(options.speech + "/**/*.flac", recursive=True))
sung = [
    f
    for f in sorted(glob.glob(options.song + "/**/*.wav", recursive=True))
    if "row" not in os.path.basename(f) and not any(h + "/" in f for h in HELD_OUT) and "__MACOSX" not in f
]
order = np.random.default_rng(1)
order.shuffle(spoken)
order.shuffle(sung)
files = [(f, s) for pair in zip(spoken, sung) for f, s in zip(pair, (False, True))]
files += [(f, False) for f in spoken[len(sung) :]] + [(f, True) for f in sung[len(spoken) :]]

began, made = time.time(), 0
for path, is_sung in files[part::parts]:
    if time.time() - began > options.minutes * 60:
        break
    seed = zlib.crc32(path.encode())
    out = f"{options.out}/{seed:08x}.npz"
    if os.path.exists(out):
        continue
    x, rate = soundfile.read(path, always_2d=True)
    x = x.mean(1)
    if rate != RATE:
        g = np.gcd(rate, RATE)
        x = resample_poly(x, RATE // g, rate // g)
    if len(x) < 1.5 * RATE or np.abs(x).max() < 1e-3:
        continue
    rng = np.random.default_rng(seed)
    if len(x) > 9 * RATE:
        start = rng.integers(0, len(x) - 9 * RATE)
        x = x[start : start + 9 * RATE]
    voice = voices.analyse(x, RATE)
    still = voices.held(voice)
    frames, late = [mel(x, RATE)], [np.zeros(len(still))]
    for _ in range(2):
        late.append(voices.lateness(rng, still))
        frames.append(mel(voices.record(voices.sing_again(voice, RATE, rng, is_sung, late[-1], still), RATE, rng), RATE))
    n = min(len(still), *map(len, frames))
    np.savez(out, frames=np.stack([prepared(f)[:n] for f in frames]).astype("float16"), late=np.stack([v[:n] for v in late]).astype("float32"))
    made += 1
print(f"part {part}: {made} clips in {time.time() - began:.0f} s")
