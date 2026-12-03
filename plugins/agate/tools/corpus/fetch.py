"""Fetch Agate's full corpus tier and write its manifests.

    python3 -I fetch.py [--dry-run] [--cache DIR] [--keep-archives] [target ...]

Targets: nsynth, egmd, vsco (default: all three). The cache is $AGATE_CORPUS_DIR, else
`.cache/agate/corpus` at the repository root (gitignored). Every choice below is a rule over
metadata (file names, the datasets' own labels, SHA-256 order), never over listening or an
analysis run, so the tune and holdout halves cannot be tuned to the analysis.

- nsynth: the whole NSynth test split (4096 notes of 53 instruments, 16 kHz, 4 s), one tarball,
  checked against the SHA-256 pinned below. Split by instrument within each (family, source).
- egmd: drum performances from E-GMD's test and validation splits (beats in 4/4 of at most 40 s),
  read out of the 96 GB zip with HTTP range requests (remotezip.py); each member's CRC-32 is
  checked. Kits and performances are split into halves first, and a render is taken only when its
  kit and its performance fall in the same half, so the halves share neither.
- vsco: sustained and decaying notes of VSCO 2 CE at a pinned commit, chosen from the library's
  own SFZ mappings (which give each sample's root key); each file is checked against its git
  blob SHA-1. Split by SFZ instrument.

Manifests land in <cache>/manifest/<target>.tsv (tab-separated, a header row): the paths are
relative to the cache.
"""

import csv
import hashlib
import json
import os
import re
import shutil
import sys
import tarfile
import urllib.request

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import remotezip  # noqa: E402

REPO = os.path.abspath(os.path.join(HERE, "..", "..", "..", ".."))
USER_AGENT = "myzel-corpus-fetch/1"

NSYNTH_URL = "http://download.magenta.tensorflow.org/datasets/nsynth/nsynth-test.jsonwav.tar.gz"
NSYNTH_SHA256 = "0f9ba5d62beba9ec4612f918d19f5e87a681822f1c566124f05fe8b27a51934c"
NSYNTH_BYTES = 349501546

EGMD_ZIP = "https://storage.googleapis.com/magentadata/datasets/e-gmd/v1.0.0/e-gmd-v1.0.0.zip"
EGMD_CSV = "https://storage.googleapis.com/magentadata/datasets/e-gmd/v1.0.0/e-gmd-v1.0.0.csv"
EGMD_CSV_SHA256 = "80677e8fb00e973f33cb91ddaaf7f0cffe55359f9a76c1833ce56c84d1d92c64"
EGMD_PER_KIT = 2
EGMD_MAX_SECONDS = 40.0

VSCO_REPO = "sgossner/VSCO-2-CE"
VSCO_SAMPLES_COMMIT = "440300901dfe9275fd84e0b7763af1f8443ae62e"  # branch master
VSCO_SFZ_COMMIT = "6dd651d55dde97fd4028699be9d4481f26917891"      # branch SFZ
# Sustained instruments (role loop and pitch), then decaying ones (pitch only).
VSCO_SUSTAINED = ["BassoonSus", "CelloEnsSusVib", "ClarinetSus", "ContrabassSusNV", "FHornSus",
                  "FluteSusNV", "OboeSusNV", "PiccoloSus", "SViolinVib", "TromboneSus",
                  "TrumpetSus", "TubaSus", "ViolaEnsSusVib", "ViolinEnsSusVib", "OrganLoud"]
VSCO_DECAYING = ["UprightPiano", "VSUpright1", "Marimba", "Harp", "Glockenspiel", "Xylophone"]
VSCO_NOTES_PER_INSTRUMENT = 6

def sha256_hex(text):
    return hashlib.sha256(text.encode()).hexdigest()


def file_sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def git_blob_sha1(path):
    with open(path, "rb") as f:
        data = f.read()
    return hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()


def get(url, dest=None):
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    with urllib.request.urlopen(req, timeout=120) as r:
        if dest is None:
            return r.read()
        tmp = dest + ".part"
        with open(tmp, "wb") as f:
            shutil.copyfileobj(r, f, 1 << 20)
        os.replace(tmp, dest)
    return None


def download_resumable(url, dest, size):
    """Resumes a partial file with a Range request."""
    have = os.path.getsize(dest) if os.path.exists(dest) else 0
    if have == size:
        return
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT,
                                               "Range": f"bytes={have}-"})
    with urllib.request.urlopen(req, timeout=120) as r, open(dest, "ab" if have else "wb") as f:
        if have and r.status != 206:
            raise OSError(f"{url}: no resume (HTTP {r.status})")
        shutil.copyfileobj(r, f, 1 << 20)


def check_space(cache, need):
    free = shutil.disk_usage(cache).free
    margin = 20 << 30  # the machine's rule: keep at least 20 GiB free
    if free - need < margin:
        raise OSError(f"not enough space in {cache}: {free / 1e9:.1f} GB free, "
                      f"{need / 1e9:.2f} GB needed plus a 20 GiB margin")


def write_tsv(path, header, rows):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", newline="") as f:
        w = csv.writer(f, delimiter="\t", lineterminator="\n")
        w.writerow(header)
        w.writerows(rows)
    print(f"  {len(rows)} rows -> {path}")


def halves(keys):
    """Alternate keys into tune and holdout in SHA-256 order: the first one is tune."""
    order = sorted(keys, key=sha256_hex)
    return {k: ("tune" if i % 2 == 0 else "holdout") for i, k in enumerate(order)}


# NSynth

def nsynth(cache, dry, keep):
    folder = os.path.join(cache, "nsynth")
    examples = os.path.join(folder, "nsynth-test", "examples.json")
    if not os.path.exists(examples):
        archive = os.path.join(cache, "archives", "nsynth-test.jsonwav.tar.gz")
        print(f"nsynth: {NSYNTH_BYTES / 1e6:.0f} MB archive, about 540 MB unpacked")
        if dry:
            return
        os.makedirs(os.path.dirname(archive), exist_ok=True)
        check_space(cache, NSYNTH_BYTES + 540e6)
        download_resumable(NSYNTH_URL, archive, NSYNTH_BYTES)
        if file_sha256(archive) != NSYNTH_SHA256:
            raise OSError(f"{archive}: SHA-256 differs from the pinned one")
        with tarfile.open(archive) as t:
            t.extractall(folder, filter="data")
        if not keep:
            os.remove(archive)
    elif dry:
        print("nsynth: present")
        return
    meta = json.load(open(examples))
    strata = {}
    for e in meta.values():
        strata.setdefault((e["instrument_family_str"], e["instrument_source_str"]), set()).add(
            e["instrument_str"])
    # One alternation over all strata in turn, so strata with one instrument alternate too.
    split, i = {}, 0
    for stratum in sorted(strata):
        for name in sorted(strata[stratum], key=sha256_hex):
            split[name] = "tune" if i % 2 == 0 else "holdout"
            i += 1
    groups = {}
    for e in meta.values():
        groups.setdefault((e["instrument_str"], e["pitch"]), set()).add(e["velocity"])
    rows = []
    for key in sorted(meta):
        e = meta[key]
        roles = ["pitch"]
        if len(groups[(e["instrument_str"], e["pitch"])]) >= 3:
            roles.append("layers")
        if not {"fast_decay", "percussive", "tempo-synced"} & set(e["qualities_str"]):
            roles.append("loop")
        rows.append([key, f"nsynth/nsynth-test/audio/{key}.wav", e["instrument_str"],
                     e["instrument_family_str"], e["instrument_source_str"], e["pitch"], 0,
                     e["velocity"], ",".join(e["qualities_str"]), ",".join(roles),
                     split[e["instrument_str"]], 16000])
    write_tsv(os.path.join(cache, "manifest", "nsynth.tsv"),
              ["id", "audio", "instrument", "family", "source", "pitch", "cents", "velocity",
               "qualities", "roles", "split", "rate"], rows)


# E-GMD

def egmd_choose(rows):
    eligible = [r for r in rows if r["split"] in ("test", "validation") and r["beat_type"] == "beat"
                and r["time_signature"] == "4-4" and r["audio_filename"]
                and float(r["duration"]) <= EGMD_MAX_SECONDS]
    kit_half = halves({r["kit_name"] for r in eligible})
    perf_half = halves({r["id"] for r in eligible})
    by_kit = {}
    for r in eligible:
        if kit_half[r["kit_name"]] == perf_half[r["id"]]:
            by_kit.setdefault(r["kit_name"], []).append(r)
    chosen, used = [], {}
    for kit in sorted(by_kit, key=sha256_hex):
        # Least-used performances first, so the set spreads over as many grooves as it can.
        cands = sorted(by_kit[kit], key=lambda r: (used.get(r["id"], 0), sha256_hex(r["audio_filename"])))
        for r in cands[:EGMD_PER_KIT]:
            used[r["id"]] = used.get(r["id"], 0) + 1
            chosen.append(dict(r, half=kit_half[kit]))
    return chosen


def egmd(cache, dry, keep):
    folder = os.path.join(cache, "egmd")
    os.makedirs(folder, exist_ok=True)
    csv_path = os.path.join(folder, "e-gmd-v1.0.0.csv")
    if not os.path.exists(csv_path):
        get(EGMD_CSV, csv_path)
    if file_sha256(csv_path) != EGMD_CSV_SHA256:
        raise OSError(f"{csv_path}: SHA-256 differs from the pinned one")
    chosen = egmd_choose(list(csv.DictReader(open(csv_path))))
    members = ["e-gmd-v1.0.0/LICENSE"]
    for r in chosen:
        members += ["e-gmd-v1.0.0/" + r["audio_filename"], "e-gmd-v1.0.0/" + r["midi_filename"]]
    print(f"egmd: {len(chosen)} renders of {len({r['id'] for r in chosen})} performances, "
          f"{len({r['kit_name'] for r in chosen})} kits")
    if dry:
        return
    raw, zf = remotezip.open_remote(EGMD_ZIP)
    need = sum(zf.getinfo(m).file_size for m in members if not remotezip.present(folder, zf.getinfo(m)))
    check_space(cache, need)
    remotezip.extract(EGMD_ZIP, folder, members, jobs=4)
    rows = [[os.path.splitext(os.path.basename(r["audio_filename"]))[0] + "-" + sha256_hex(r["kit_name"])[:6],
             "egmd/e-gmd-v1.0.0/" + r["audio_filename"], "egmd/e-gmd-v1.0.0/" + r["midi_filename"],
             r["kit_name"], r["id"], r["style"], r["bpm"], f"{float(r['duration']):.3f}", "onsets",
             r["half"], 44100] for r in chosen]
    write_tsv(os.path.join(cache, "manifest", "egmd.tsv"),
              ["id", "audio", "midi", "kit", "performance", "style", "bpm", "duration", "roles",
               "split", "rate"], rows)


# VSCO 2 CE

def parse_sfz(text):
    """Regions of a simple SFZ: default_path, <group> defaults, the opcodes Agate's labels need.

    `sample` and `default_path` run to the end of the line (they may hold spaces); other opcodes
    are whitespace-separated.
    """
    regions, group, current, default_path, header = [], {}, None, "", None
    for line in text.splitlines():
        line = line.split("//", 1)[0]
        for part in re.split(r"(<\w+>)", line):
            part = part.strip()
            if not part:
                continue
            if part.startswith("<"):
                header = part
                if header == "<group>":
                    group = {}
                elif header == "<region>":
                    current = dict(group)
                    regions.append(current)
                continue
            for key, value in opcodes(part):
                if key == "default_path":
                    default_path = value.replace("\\", "/")
                elif header == "<group>":
                    group[key] = value
                elif header == "<region>":
                    current[key] = value
    for r in regions:
        r["path"] = default_path + r["sample"].replace("\\", "/")
    return regions


def opcodes(part):
    out = []
    while part:
        m = re.match(r"(\w+)=", part)
        if not m:
            break
        key, rest = m.group(1), part[m.end():]
        if key in ("sample", "default_path"):
            out.append((key, rest.strip()))
            break
        value, _, part = rest.partition(" ")
        out.append((key, value))
        part = part.strip()
    return out


def vsco_choose(sfz_texts):
    chosen = []
    for name, text in sfz_texts.items():
        regions = [r for r in parse_sfz(text) if "pitch_keycenter" in r]
        keys = sorted({int(r["pitch_keycenter"]) for r in regions})
        if not keys:
            continue
        step = max(1, len(keys) // VSCO_NOTES_PER_INSTRUMENT)
        picked = keys[::step][:VSCO_NOTES_PER_INSTRUMENT]
        for k in picked:
            at_key = sorted((r for r in regions if int(r["pitch_keycenter"]) == k),
                            key=lambda r: (int(r.get("lovel", 0)), r["path"]))
            layers = [at_key[0]] + ([at_key[-1]] if len(at_key) > 1 else [])
            for i, r in enumerate(layers):
                chosen.append(dict(instrument=name, key=k, cents=int(float(r.get("tune", 0))),
                                   path=r["path"], layer="low" if i == 0 else "high"))
    return chosen


def vsco(cache, dry, keep):
    folder = os.path.join(cache, "vsco")
    sfz_dir = os.path.join(folder, "sfz")
    os.makedirs(sfz_dir, exist_ok=True)
    texts = {}
    for name in VSCO_SUSTAINED + VSCO_DECAYING:
        path = os.path.join(sfz_dir, name + ".sfz")
        if not os.path.exists(path):
            get(f"https://raw.githubusercontent.com/{VSCO_REPO}/{VSCO_SFZ_COMMIT}/{name}.sfz", path)
        texts[name] = open(path, encoding="utf-8", errors="replace").read()
    tree_path = os.path.join(folder, "tree.json")
    if not os.path.exists(tree_path):
        get(f"https://api.github.com/repos/{VSCO_REPO}/git/trees/{VSCO_SAMPLES_COMMIT}?recursive=1",
            tree_path)
    blobs = {b["path"]: b for b in json.load(open(tree_path))["tree"] if b["type"] == "blob"}
    lower = {p.lower(): p for p in blobs}
    chosen = vsco_choose(texts)
    missing = [c for c in chosen if c["path"].lower() not in lower]
    chosen = [dict(c, path=lower[c["path"].lower()]) for c in chosen if c["path"].lower() in lower]
    need = sum(blobs[c["path"]]["size"] for c in chosen
               if not os.path.exists(os.path.join(folder, "samples", c["path"])))
    print(f"vsco: {len(chosen)} files of {len({c['instrument'] for c in chosen})} instruments, "
          f"{need / 1e6:.0f} MB to fetch; {len(missing)} mapped samples not in the tree")
    if dry:
        return
    check_space(cache, need)
    for c in chosen:
        dest = os.path.join(folder, "samples", c["path"])
        blob = blobs[c["path"]]
        if os.path.exists(dest) and git_blob_sha1(dest) == blob["sha"]:
            continue
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        url = (f"https://raw.githubusercontent.com/{VSCO_REPO}/{VSCO_SAMPLES_COMMIT}/"
               + urllib.request.quote(c["path"]))
        get(url, dest)
        if git_blob_sha1(dest) != blob["sha"]:
            raise OSError(f"{dest}: git blob SHA-1 differs from the tree's")
    for extra in ("LICENSE", "Readme.txt"):
        dest = os.path.join(folder, extra)
        if not os.path.exists(dest):
            get(f"https://raw.githubusercontent.com/{VSCO_REPO}/{VSCO_SAMPLES_COMMIT}/{extra}", dest)
    split = halves(set(VSCO_SUSTAINED + VSCO_DECAYING))
    rows = []
    for c in chosen:
        roles = "pitch,loop" if c["instrument"] in VSCO_SUSTAINED else "pitch"
        rows.append([os.path.splitext(os.path.basename(c["path"]))[0], "vsco/samples/" + c["path"],
                     c["instrument"], c["key"], c["cents"], c["layer"], roles, split[c["instrument"]]])
    write_tsv(os.path.join(cache, "manifest", "vsco.tsv"),
              ["id", "audio", "instrument", "pitch", "cents", "layer", "roles", "split"], rows)


def main(argv):
    dry = "--dry-run" in argv
    keep = "--keep-archives" in argv
    cache = os.environ.get("AGATE_CORPUS_DIR", os.path.join(REPO, ".cache", "agate", "corpus"))
    if "--cache" in argv:
        cache = argv[argv.index("--cache") + 1]
    targets = [a for a in argv if not a.startswith("--") and a != cache] or ["nsynth", "egmd", "vsco"]
    os.makedirs(cache, exist_ok=True)
    for t in targets:
        {"nsynth": nsynth, "egmd": egmd, "vsco": vsco}[t](cache, dry, keep)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
