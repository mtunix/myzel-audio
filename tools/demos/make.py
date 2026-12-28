"""Renders the website's audio demos (tools/demos/README.md).

    python3 -I tools/demos/make.py <build-dir> [plugin ...]

For each plugin's <plugin>.json: cuts and balances the source from the corpus caches, renders every
version through <build-dir>/tools/demos/<Name>Demo_artefacts/Release/<Name>Demo, matches loudness
and writes site/audio/<plugin>/<nn>.mp3 plus site/audio/demos.json, which the site's player reads.
Needs NumPy and ffmpeg.
"""

import json
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
SITE_AUDIO = os.path.join(ROOT, "site", "audio")
CACHE = os.environ.get("MYZEL_CACHE", os.path.expanduser("~/.cache/myzel"))

TARGET_LUFS = -16.0     # every matched version, before the peak check
PEAK_CEILING_DB = -1.0  # sample peak; MP3 adds a little, so this leaves room
FADE_OUT = 1.0          # seconds at the end of every version, so the loop wraps quietly


def decode(path, rate):
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-ac", "2", "-ar", str(rate),
                          "-f", "f32le", "-"], capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32).reshape(-1, 2).astype(np.float64)


def probe_rate(path):
    out = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "a:0", "-show_entries",
                          "stream=sample_rate", "-of", "csv=p=0", path],
                         capture_output=True, text=True, check=True).stdout
    return int(out.strip())


def lufs(x, rate):
    """Integrated loudness (EBU R128) by ffmpeg's ebur128 filter."""
    out = subprocess.run(["ffmpeg", "-v", "info", "-nostats", "-f", "f32le", "-ar", str(rate), "-ac", "2",
                          "-i", "-", "-af", "ebur128", "-f", "null", "-"],
                         input=x.astype(np.float32).tobytes(), capture_output=True, check=True).stderr.decode()
    summary = out[out.rindex("Summary:"):]
    value = summary.split("I:", 1)[1].split("LUFS", 1)[0]
    return float(value)


def db(gain):
    return 10.0 ** (gain / 20.0)


def fade(x, rate, seconds, at_end):
    n = min(len(x), int(seconds * rate))
    ramp = 0.5 - 0.5 * np.cos(np.linspace(0.0, np.pi, n))
    if at_end:
        x[-n:] *= ramp[::-1, None]
    else:
        x[:n] *= ramp[:, None]


def source(spec, rate):
    """The parts cut at the window, each balanced to its loudness, summed and set to the input level.
    With `tracks` they stay apart, one mono channel each. An instrument has no parts: silence, for the length."""
    s = spec["source"]
    if "parts" not in s:
        return np.zeros((int(s["length"] * rate), 2))
    start, length = int(s["start"] * rate), int(s["length"] * rate)
    parts = []
    for part in s["parts"]:
        x = decode(os.path.join(CACHE, part["file"]), rate)[start:start + length]
        x = np.concatenate([x, np.zeros((length - len(x), 2))])
        parts.append(x * db(part["lufs"] - lufs(x, rate)))
    gain = db(s["level"] - lufs(sum(parts), rate))
    mix = np.stack([p[:, 0] for p in parts], axis=1) * gain if s.get("tracks") else sum(parts) * gain
    fade(mix, rate, 0.01, at_end=False)
    fade(mix, rate, 0.01, at_end=True)
    return np.concatenate([mix, np.zeros((int(s.get("pad", 0.0) * rate), mix.shape[1]))])


def write_wav(path, x, rate):
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "f32le", "-ar", str(rate), "-ac", str(x.shape[1]), "-i", "-",
                    "-c:a", "pcm_f32le", path], input=x.astype(np.float32).tobytes(), check=True)


def encode(path, x, rate):
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "f32le", "-ar", str(rate), "-ac", "2", "-i", "-",
                    "-c:a", "libmp3lame", "-q:a", "2", path], input=x.astype(np.float32).tobytes(), check=True)


def note(version):
    if "note" in version:
        return version["note"]
    return f"Factory preset “{version['preset']}”" if "preset" in version else ""


def make(plugin, build_dir):
    with open(os.path.join(HERE, f"{plugin}.json"), encoding="utf-8") as f:
        spec = json.load(f)

    name = plugin.capitalize()
    renderer = os.path.join(build_dir, "tools", "demos", f"{name}Demo_artefacts", "Release", f"{name}Demo")
    parts = spec["source"].get("parts")
    rate = probe_rate(os.path.join(CACHE, parts[0]["file"])) if parts else spec["source"]["rate"]

    print(f"{plugin}: source", flush=True)
    with tempfile.TemporaryDirectory() as work:
        dry = source(spec, rate)
        source_wav = os.path.join(work, "source.wav")
        write_wav(source_wav, dry, rate)

        print(f"{plugin}: rendering", flush=True)
        subprocess.run([renderer, os.path.join(HERE, f"{plugin}.json"), source_wav, work],
                       env={**os.environ, "MYZEL_CACHE": CACHE}, check=True)

        versions = []
        for i, v in enumerate(spec["versions"]):
            x = dry.copy() if v.get("dry") else decode(os.path.join(work, f"{i}.wav"), rate)
            versions.append(x[:len(dry)])

    dry_gain = TARGET_LUFS - lufs(versions[0], rate)
    gains = []
    for v, x in zip(spec["versions"], versions):
        gains.append(TARGET_LUFS - lufs(x, rate) if v.get("match", True) else dry_gain + v.get("gain", 0.0))

    # One trim for the whole demo, so no version clips and the versions keep their relation.
    peaks = [20 * np.log10(np.max(np.abs(x)) + 1e-12) + g for x, g in zip(versions, gains)]
    trim = min(0.0, PEAK_CEILING_DB - max(peaks))

    out_dir = os.path.join(SITE_AUDIO, plugin)
    os.makedirs(out_dir, exist_ok=True)
    for old in os.listdir(out_dir):
        os.remove(os.path.join(out_dir, old))

    entries = []
    for i, (v, x, g) in enumerate(zip(spec["versions"], versions, gains)):
        y = x * db(g + trim)
        fade(y, rate, FADE_OUT, at_end=True)
        file = f"{i:02d}.mp3"
        encode(os.path.join(out_dir, file), y, rate)
        entries.append({"label": v["label"], "file": f"audio/{plugin}/{file}", "note": note(v)})
        print(f"  {plugin:<9} {v['label']:<18} {lufs(y, rate):6.1f} LUFS  peak {20 * np.log10(np.max(np.abs(y)) + 1e-12):5.1f} dBFS")

    return {"title": spec["title"], "credit": spec["credit"], "seconds": round(len(dry) / rate, 3),
            "versions": entries}


def main(argv):
    if not argv:
        print(__doc__, file=sys.stderr)
        return 2
    build_dir, plugins = argv[0], argv[1:]
    if not plugins:
        plugins = sorted(f[:-5] for f in os.listdir(HERE) if f.endswith(".json"))

    manifest_path = os.path.join(SITE_AUDIO, "demos.json")
    manifest = {}
    if os.path.exists(manifest_path):
        with open(manifest_path, encoding="utf-8") as f:
            manifest = json.load(f)

    with ThreadPoolExecutor(max_workers=3) as pool:
        manifest.update(zip(plugins, pool.map(lambda p: make(p, build_dir), plugins)))

    with open(manifest_path, "w", encoding="utf-8") as f:
        json.dump(dict(sorted(manifest.items())), f, indent=2, ensure_ascii=False)
        f.write("\n")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
