"""Cut Agate's committed test excerpts from the full tier.

    python3 -I make_excerpts.py [--cache DIR] --out plugins/agate/tests/corpus

Needs the full tier (fetch.py) for its manifests, numpy and ffmpeg. Every choice is a rule over
the manifests in SHA-256 order, from the tune half only, so the holdout half never appears in CI:

- pitch: six NSynth notes (keys 21 … 108, velocity 100, no `multiphonic` quality), one per
  (family, source) in PITCH_KINDS, the first in SHA-256 order of the note id; whole files.
- layers: one NSynth velocity stack (acoustic, all five velocities, no `fast_decay`): velocities
  25, 75 and 127 of the first (instrument, key) in SHA-256 order; whole files. NSynth notes are
  peak-normalised, so this stack tests the order fallback; the VSCO pair below tests loudness.
- loop: five VSCO 2 CE notes, one per instrument in VSCO_KINDS (four sustained, role `loop`; the
  upright piano, role `pitch`), the `high` layer at the instrument's median mapped key; the first
  3 s, mixed to mono, 5 ms raised-cosine fade out. The file keeps the sample's own name, so the
  name parser sees VSCO's two octave conventions.
- layers: the `low` layer at the same key of VSCO_LAYERS, cut the same way, so that it and its
  `high` layer above form a pair at natural levels.
- onsets: three E-GMD renders on distinct kits, the first in SHA-256 order of the row id, leaving
  out EGMD_MISALIGNED; the first 6 s, 5 ms fade out, and the MIDI note-ons inside as
  `<file>.onsets.tsv`.

Sample values are not resampled, normalised or dithered; bit depth is kept, mono sums halve.
"""

import csv
import hashlib
import os
import subprocess
import sys

import numpy as np

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import fetch  # noqa: E402
import midi  # noqa: E402

PITCH_KINDS = [("keyboard", "acoustic"), ("guitar", "acoustic"), ("brass", "acoustic"),
               ("reed", "acoustic"), ("organ", "electronic"), ("bass", "synthetic")]
VSCO_KINDS = ["BassoonSus", "SViolinVib", "TrumpetSus", "ViolaEnsSusVib", "VSUpright1"]
VSCO_LAYERS = "TrumpetSus"
# Performances whose audio runs about 50 ms behind their MIDI file in every render measured in M0
# (the tune half; src/dsp/analysis/NOTES.md, *Slicing*).
EGMD_MISALIGNED = ("drummer7/eval_session/7", "drummer8/eval_session/9")
LOOP_SECONDS = 3.0
ONSET_SECONDS = 6.0
FADE_MS = 5.0


def sha(text):
    return hashlib.sha256(text.encode()).hexdigest()


def file_sha256(path):
    return fetch.file_sha256(path)


def manifest(cache, name):
    return list(csv.DictReader(open(os.path.join(cache, "manifest", name + ".tsv")), delimiter="\t"))


def decode(path):
    """Integer samples left-justified in int32, shape (n, ch), the rate and the source bit depth."""
    info = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "a:0", "-show_entries",
                           "stream=sample_rate,channels,bits_per_sample,bits_per_raw_sample",
                           "-of", "default=nw=1", path], capture_output=True, text=True, check=True)
    meta = dict(line.split("=", 1) for line in info.stdout.split())
    bits = int(meta.get("bits_per_sample") or 0) or int(meta.get("bits_per_raw_sample") or 0)
    raw = subprocess.run(["ffmpeg", "-v", "error", "-nostdin", "-i", path, "-map", "0:a:0",
                          "-f", "s32le", "-acodec", "pcm_s32le", "-"], capture_output=True, check=True)
    ch = int(meta["channels"])
    x = np.frombuffer(raw.stdout, dtype="<i4").reshape(-1, ch)
    return x, int(meta["sample_rate"]), bits


def write_flac(path, x, rate, bits):
    """x: int64 values in the source's bit depth, shape (n,) or (n, ch)."""
    x = x.reshape(len(x), -1)
    fmt = "s16" if bits <= 16 else "s32"
    data = (x.astype("<i2") if bits <= 16 else (x.astype(np.int64) << 8).astype("<i4")).tobytes()
    cmd = ["ffmpeg", "-v", "error", "-nostdin", "-y", "-f", fmt + "le", "-ar", str(rate),
           "-ac", str(x.shape[1]), "-i", "-", "-map_metadata", "-1", "-fflags", "+bitexact",
           "-flags:a", "+bitexact", "-c:a", "flac", "-compression_level", "8"]
    if bits > 16:
        cmd += ["-sample_fmt", "s32", "-bits_per_raw_sample", "24"]
    subprocess.run(cmd + ["-f", "flac", path + ".part"], input=data, check=True)
    os.replace(path + ".part", path)


def fade_out(x, rate):
    n = int(round(FADE_MS * 1e-3 * rate))
    g = 0.5 * (1 + np.cos(np.pi * (np.arange(n) + 0.5) / n))
    y = x.astype(np.float64)
    y[-n:] *= g[:, None] if y.ndim == 2 else g
    return np.round(y).astype(np.int64)


def choose(cache):
    picks = []
    ns = [r for r in manifest(cache, "nsynth") if r["split"] == "tune"]
    for family, source in PITCH_KINDS:
        cands = [r for r in ns if r["family"] == family and r["source"] == source
                 and 21 <= int(r["pitch"]) <= 108 and r["velocity"] == "100"
                 and "multiphonic" not in r["qualities"].split(",")]
        r = min(cands, key=lambda r: sha(r["id"]))
        picks.append(dict(role="pitch", corpus="NSynth", row=r, start=0.0, length=None))
    stacks = {}
    for r in ns:
        if r["source"] == "acoustic" and "fast_decay" not in r["qualities"].split(","):
            stacks.setdefault((r["instrument"], r["pitch"]), {})[r["velocity"]] = r
    full = [k for k, v in stacks.items() if len(v) == 5 and 21 <= int(k[1]) <= 108]
    key = min(full, key=lambda k: sha(f"{k[0]}-{k[1]}"))
    for v in ("25", "75", "127"):
        picks.append(dict(role="layers", corpus="NSynth", row=stacks[key][v], start=0.0, length=None))
    vsall = [r for r in manifest(cache, "vsco") if r["split"] == "tune"]
    vs = [r for r in vsall if r["layer"] == "high"]
    for inst in VSCO_KINDS:
        rows = sorted((r for r in vs if r["instrument"] == inst), key=lambda r: int(r["pitch"]))
        r = rows[(len(rows) - 1) // 2]
        role = "loop" if inst in fetch.VSCO_SUSTAINED else "pitch"
        picks.append(dict(role=role, corpus="VSCO 2 CE", row=r, start=0.0, length=LOOP_SECONDS))
        if inst == VSCO_LAYERS:
            low = [x for x in vsall if x["instrument"] == inst and x["pitch"] == r["pitch"]
                   and x["layer"] == "low"]
            picks.append(dict(role="layers", corpus="VSCO 2 CE", row=low[0], start=0.0,
                              length=LOOP_SECONDS))
    eg = sorted((r for r in manifest(cache, "egmd") if r["split"] == "tune"), key=lambda r: sha(r["id"]))
    kits = set()
    for r in eg:
        if (r["kit"] in kits or float(r["duration"]) < ONSET_SECONDS + 1
                or r["performance"] in EGMD_MISALIGNED):
            continue
        kits.add(r["kit"])
        picks.append(dict(role="onsets", corpus="E-GMD", row=r, start=0.0, length=ONSET_SECONDS))
        if len(kits) == 3:
            break
    return picks


def excerpt_name(p):
    r = p["row"]
    if p["corpus"] == "NSynth":
        return "nsynth-" + r["id"]
    if p["corpus"] == "VSCO 2 CE":
        return "vsco-" + r["id"]
    return "egmd-" + os.path.splitext(os.path.basename(r["audio"]))[0] + "-" + r["id"].rsplit("-", 1)[1]


def build(cache, out):
    os.makedirs(out, exist_ok=True)
    rows = []
    for p in choose(cache):
        r = p["row"]
        src = os.path.join(cache, r["audio"])
        x, rate, bits = decode(src)
        shift = 32 - bits
        x = x.astype(np.int64) >> shift
        n0 = int(round(p["start"] * rate))
        n1 = len(x) if p["length"] is None else n0 + int(round(p["length"] * rate))
        x = x[n0:n1]
        if x.shape[1] == 2:
            x = np.floor((x[:, 0] + x[:, 1]) / 2).astype(np.int64)[:, None]
        if p["length"] is not None:
            x = fade_out(x, rate)
        name = excerpt_name(p)
        write_flac(os.path.join(out, name + ".flac"), x, rate, bits)
        member = r["audio"].split("/", 1)[1]
        rows.append([name, p["role"], p["corpus"], member, file_sha256(src), f"{p['start']:.3f}",
                     f"{len(x) / rate:.3f}", rate, bits, r.get("pitch", ""), r.get("cents", ""),
                     r.get("velocity", ""), r.get("instrument", r.get("kit", ""))])
        if p["role"] == "onsets":
            ons = midi.note_ons(os.path.join(cache, r["midi"]))
            with open(os.path.join(out, name + ".onsets.tsv"), "w") as f:
                f.write("time\tnote\tvelocity\n")
                for t, note, vel in ons:
                    if p["start"] <= t < p["start"] + p["length"] - FADE_MS * 1e-3:
                        f.write(f"{t - p['start']:.6f}\t{note}\t{vel}\n")
        print(f"  {name}.flac  {p['role']}  {len(x) / rate:.2f} s  {rate} Hz  {bits}-bit")
    with open(os.path.join(out, "excerpts.tsv"), "w") as f:
        f.write("file\trole\tcorpus\tsource\tsha256\tstart\tlength\trate\tbits\tpitch\tcents\t"
                "velocity\tinstrument\n")
        for row in rows:
            f.write("\t".join(str(v) for v in row) + "\n")


def main(argv):
    cache = os.environ.get("AGATE_CORPUS_DIR", os.path.join(fetch.REPO, ".cache", "agate", "corpus"))
    if "--cache" in argv:
        cache = argv[argv.index("--cache") + 1]
    if "--out" not in argv:
        print(__doc__)
        return 2
    build(cache, argv[argv.index("--out") + 1])
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
