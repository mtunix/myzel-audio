"""Build Agate's factory content pack from CC0 recordings (README.md beside this file).

    python3 -I factory.py fetch  [--cache DIR]            download the files the set uses, check them
    python3 -I factory.py specs  [--cache DIR]            write one instrument spec per instrument
    python3 -I factory.py build  [--cache DIR] --tool T   AgateContent build, the Quick loop, pack, check
    python3 -I factory.py all    [--cache DIR] --tool T   all three
    python3 -I factory.py list                            the set, one line per instrument

The cache is --cache, else $AGATE_CONTENT_DIR, else `.cache/agate/content` at the repository root
(gitignored): src/ the downloads, specs/ the specs, stage/ the built instruments, out/ the pack and
its reports, listening/ the demo renders. T is the AgateContent executable
(build/plugins/agate/tools/AgateContent).

Every source is pinned to a commit; every file is checked against its git blob SHA-1 from the
commit's tree, and its SHA-256 against sources.lock.tsv beside this file (written on the first
fetch, committed, checked on every later one). A source's licence file must hold the CC0 1.0 legal
code, or the fetch stops.
"""

import argparse
import hashlib
import json
import os
import re
import shutil
import statistics
import subprocess
import sys
import urllib.parse
import urllib.request

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", "..", ".."))
LOCK = os.path.join(HERE, "sources.lock.tsv")
USER_AGENT = "myzel-content-fetch/1"
PACK_NAME = "Agate Factory"
PACK_VERSION = "0.1.0"
SIZE_BUDGET = 300 * 1000 * 1000    # bytes, the pack (README.md, Size)
FREE_SPACE_FLOOR = 8 * 1000 ** 3   # the machine's rule: keep 8 GB free

# ------------------------------------------------------------------------------------------------
# Sources: CC0 1.0 only, each pinned to a commit.

SOURCES = {
    "vcsl": dict(repo="sgossner/VCSL", commit="c1ea7bcc3c7309650ab0da9d15c9cd1fbc4a4c7e",
                 licence="LICENSE", readme="README.md",
                 title="Versilian Community Sample Library (VCSL)", by="Versilian Studios",
                 url="https://github.com/sgossner/VCSL"),
    "vsco": dict(repo="sgossner/VSCO-2-CE", commit="440300901dfe9275fd84e0b7763af1f8443ae62e",
                 licence="LICENSE", readme="Readme.txt",
                 title="VS Chamber Orchestra 2: Community Edition",
                 by="Versilian Studios (Sam Gossner) and Ivy Audio (Simon Dalzell)",
                 url="https://versilian-studios.com/vsco-community/"),
    "vsco-sfz": dict(repo="sgossner/VSCO-2-CE", commit="6dd651d55dde97fd4028699be9d4481f26917891",
                     licence="LICENSE", readme=None, title="VSCO 2 CE SFZ mappings (branch SFZ)",
                     by="Versilian Studios", url="https://github.com/sgossner/VSCO-2-CE/tree/SFZ"),
    "osiris": dict(repo="sfzinstruments/Osiris_Piano", commit="18c6afccb60cff458edbf7c394571783e074e1e9",
                   licence="LICENSE", readme="beta_notes.txt", title="Osiris Piano",
                   by="Versilian Studios and Karoryfer Samples",
                   url="https://github.com/sfzinstruments/Osiris_Piano"),
    "vocal": dict(repo="sfzinstruments/legato_vocal_tutorial", commit="fac6461ee4c7f498b23246eced644616fa58d2ec",
                  licence="LICENSE", readme="readme.txt",
                  title="Legato vocal tutorial (the a vowel of Hadzi-Fia)", by="Karoryfer Samples",
                  url="https://github.com/sfzinstruments/legato_vocal_tutorial"),
    "cosmonaut": dict(repo="sfzinstruments/karoryfer.caveman-cosmonaut", commit="9de9bcfcbc6d2b20bea5c1116cd07a310febc339",
                      licence="LICENSE", readme="readme.txt", title="Caveman Cosmonaut (a Unitra B-11 organ)",
                      by="Karoryfer Samples", url="https://github.com/sfzinstruments/karoryfer.caveman-cosmonaut"),
    "virtuosity": dict(repo="sfzinstruments/virtuosity_drums", commit="9f04cf9a734527edfbb0a4eee1f674e45bbf71bc",
                       licence="LICENSE", readme="README.md", title="Virtuosity Drums",
                       by="Versilian Studios and Karoryfer Samples",
                       url="https://github.com/sfzinstruments/virtuosity_drums"),
}

CC0_MARKERS = ("CC0 1.0 Universal", "Statement of Purpose", "Waiver")


def cc0_licence(source):
    s = SOURCES[source]
    return dict(spdx="CC0-1.0",
                attribution=f"{s['title']} by {s['by']}, CC0 1.0 (no attribution required; given with thanks); "
                            "trimmed, looped and converted to FLAC for Agate",
                url=s["url"])

# ------------------------------------------------------------------------------------------------
# Helpers


def cache_dir(args):
    if args.cache:
        return os.path.abspath(args.cache)
    env = os.environ.get("AGATE_CONTENT_DIR")
    return os.path.abspath(env) if env else os.path.join(REPO, ".cache", "agate", "content")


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


NOTE = re.compile(r"^([A-Ga-g])([#b]?)(-?\d+)$")
PITCH_CLASS = dict(c=0, d=2, e=4, f=5, g=7, a=9, b=11)


def note_key(name, c4):
    """The MIDI key of a note name; c4 is the key the source calls C4 (60 scientific, 72 when C3 = 60)."""
    m = NOTE.match(name)
    if not m:
        raise ValueError(f"not a note name: {name}")
    pc = PITCH_CLASS[m.group(1).lower()] + {"#": 1, "b": -1, "": 0}[m.group(2)]
    return c4 + 12 * (int(m.group(3)) - 4) + pc


def velocity_layers(n):
    """n even layers over 1-127 (the ranges a drop's even split gives)."""
    return [(round(127 * i / n) + 1, round(127 * (i + 1) / n)) for i in range(n)]


def key_ranges(roots, extend=7, lo=0, hi=127):
    """Each root's keys: up to the midpoint with its neighbours, the outer ones a fifth beyond (Mapping rule)."""
    roots = sorted(set(roots))
    out = {}
    for i, r in enumerate(roots):
        a = max(lo, r - extend) if i == 0 else (roots[i - 1] + r) // 2 + 1
        b = min(hi, r + extend) if i == len(roots) - 1 else (r + roots[i + 1]) // 2
        out[r] = (a, b)
    return out


def parse_sfz(text):
    """Headers and opcodes of a simple SFZ (no #include, #define kept literal): a list of (header, {opcode: value})."""
    out = []
    current = None
    text = re.sub(r"//[^\n]*", "", text)
    for token in re.finditer(r"<(\w+)>|(\w+)=(.*?)(?=\s+\w+=|\s*<|\s*$)", text, re.M | re.S):
        if token.group(1):
            current = (token.group(1), {})
            out.append(current)
        elif current is not None:
            current[1][token.group(2)] = token.group(3).strip()
    return out


def sfz_regions(text, default_path=""):
    """Regions with <control>, <global>, <master> and <group> opcodes folded in; sample paths '/'-separated."""
    regions, inherited = [], {"global": {}, "master": {}, "group": {}}
    path = default_path
    for header, ops in parse_sfz(text):
        if header == "control":
            path = ops.get("default_path", path).replace("\\", "/")
        elif header in inherited:
            inherited[header] = dict(ops)
            if header == "global":
                inherited["master"], inherited["group"] = {}, {}
            elif header == "master":
                inherited["group"] = {}
        elif header == "region":
            r = {"pitch_keycenter": "60", **inherited["global"], **inherited["master"], **inherited["group"], **ops}
            r["sample"] = (path + r["sample"]).replace("\\", "/")
            regions.append(r)
    return regions


# ------------------------------------------------------------------------------------------------
# The set (README.md, Selection rule). An instrument is a dict the build turns into a spec:
#   zones: source, path (in the source), root, sourceRoot and sourceWhat (the source's own mapping),
#          keyLo, keyHi, velLo, velHi, group, and optionally levelDb, rr (position, length).
#   groups: name -> {trigger, chokeClass, chokedBy}; settings: globals, loop ("auto" or "none").


class Inst:
    def __init__(self, slug, name, category, source, description, keywords, demo, chord,
                 loop="none", pitched=True, globals_=None, voice=None, groups=None, crop_db=-60.0):
        self.slug, self.name, self.category, self.source = slug, name, category, source
        self.description, self.keywords, self.demo, self.chord = description, keywords, demo, chord
        self.loop, self.pitched, self.crop_db = loop, pitched, crop_db
        self.globals = globals_ or {}
        self.voice = voice or {}
        self.groups = groups or {}
        self.zones = []
        self.texts = []     # program files read for the mapping: (source, path)
        self.sources = {source}

    def add(self, source, path, root, source_root, source_what, keys, vel, group="Main", level_db=0.0, rr=None,
            loop=None, fine_tune=0, one_shot=False):
        self.sources.add(source)
        z = dict(source=source, path=path, root=root, sourceRoot=source_root, sourceWhat=source_what,
                 keyLo=keys[0], keyHi=keys[1], velLo=vel[0], velHi=vel[1], group=group, levelDb=level_db)
        if fine_tune:
            z["fineTune"] = fine_tune               # cents, the source region's tune
        if one_shot:
            z["oneShot"] = True                     # the source region's loop_mode=one_shot: key up does not release it
        if root != source_root:
            z["transpose"] = root - source_root     # a deliberate change of the source's root (README.md, Selection rule)
        if rr:
            z["rrPosition"], z["rrLength"] = rr
        if loop:
            z["loop"] = loop
        self.zones.append(z)


def tree_files(trees, source, prefix):
    return sorted(t["path"] for t in trees[source]["tree"] if t["type"] == "blob" and t["path"].startswith(prefix))


def text_of(cache, source, path):
    with open(os.path.join(cache, "src", source, path), encoding="utf-8", errors="replace") as f:
        return f.read()


def melodic_from_names(inst, trees, source, prefix, pattern, layers, c4, what, group="Main", rr_pick=None):
    """Zones from file names: pattern's groups `note` and `layer`; layers lists the layer names soft to loud.
    A note missing a layer takes its nearest louder layer there (or its nearest softer one)."""
    found = {}
    for path in tree_files(trees, source, prefix):
        m = re.search(pattern, os.path.basename(path))
        if not m or m.group("layer") not in layers:
            continue
        key = note_key(m.group("note"), c4)
        rr = m.groupdict().get("rr")
        slot = (key, m.group("layer"))
        if slot in found and rr_pick is not None and not rr_pick(rr, found[slot][1]):
            continue
        if slot not in found or rr_pick is not None:
            found[slot] = (path, rr)
    roots = sorted({k for k, _ in found})
    ranges = key_ranges(roots)
    vels = velocity_layers(len(layers))
    for key in roots:
        have = [layers.index(l) for (k, l) in found if k == key]
        for i, vel in enumerate(vels):
            louder = [j for j in have if j >= i]
            j = min(louder) if louder else max(have)
            path = found[(key, layers[j])][0]
            inst.add(source, path, key, key, f"{what}: the file name's note", ranges[key], vel, group)
    return roots


def from_sfz(inst, cache, source, program, samples_source, group="Main", vel=None, key_filter=None,
             keep_ranges=True, what=None, level=True):
    """Zones from a source SFZ: its pitch_keycenter is the source mapping."""
    inst.texts.append((source, program))
    regions = sfz_regions(text_of(cache, source, program))
    out = []
    for r in regions:
        root = int(r["pitch_keycenter"])
        lo, hi = int(r.get("lokey", root)), int(r.get("hikey", root))
        if key_filter:
            lo, hi = key_filter(lo, hi)
            if lo > hi:
                continue
        v = vel or (max(1, int(r.get("lovel", 1))), int(r.get("hivel", 127)))
        out.append(r)
        inst.add(samples_source, r["sample"], root, root, what or f"{program}: pitch_keycenter",
                 (lo, hi), v, group, float(r.get("volume", 0.0)) if level else 0.0, fine_tune=region_tune(r),
                 one_shot=r.get("loop_mode") == "one_shot")
    return out


def region_tune(r):
    """A source region's fine tune in cents. Any other opcode that moves pitch stops the build: the mapping would
    drop it silently (README.md, Selection rule)."""
    for op in ("transpose", "pitch", "pitch_keytrack", "pitch_veltrack", "bend_up", "bend_down"):
        if op in r and not (op == "pitch_keytrack" and r[op] == "100"):
            raise SystemExit(f"{r['sample']}: {op}={r[op]} is not carried into the instrument")
    cents = int(r.get("tune", 0))
    if abs(cents) > 100:
        raise SystemExit(f"{r['sample']}: tune={cents} is beyond a zone's fine tune (100 cents)")
    return cents


def trim_overlaps(zones):
    """Zones of one layer whose key ranges overlap: each shared key goes to the nearer root (the source relies on
    note_polyphony=1 to mask the overlap; Agate layers overlapping zones)."""
    zones = sorted(zones, key=lambda z: z["root"])
    for a, b in zip(zones, zones[1:]):
        if a["keyHi"] >= b["keyLo"]:
            edge = (a["root"] + b["root"]) // 2
            a["keyHi"], b["keyLo"] = min(a["keyHi"], edge), max(b["keyLo"], edge + 1)


def resolve(base_program, sample):
    return os.path.normpath(os.path.join(os.path.dirname(base_program), sample)).replace("\\", "/")


def build_set(cache, trees):
    insts = []
    piano = Inst("osiris-piano", "Osiris Piano", "Piano", "osiris",
                 "An acoustic piano, close and soft: two velocity layers, mic A, the noise-reduced set.",
                 ["piano", "acoustic", "keys"], "keys", [48, 55, 60, 64, 67, 72],
                 globals_=dict(ampRelease=1150.0))
    for layer, vel in (("vl1", (1, 63)), ("vl2", (64, 127))):
        program = f"Programs/modules/mappings/uc_mica_{layer}_map.sfz"
        piano.texts.append(("osiris", program))
        first = len(piano.zones)
        for r in sfz_regions(text_of(cache, "osiris", program)):
            root = int(r["pitch_keycenter"])
            piano.add("osiris", resolve("Programs/x.sfz", r["sample"]), root, root, f"{program}: pitch_keycenter",
                      (int(r["lokey"]), int(r["hikey"])), vel, fine_tune=region_tune(r),
                      one_shot=r.get("loop_mode") == "one_shot")
        trim_overlaps(piano.zones[first:])
    insts.append(piano)

    harpsi = Inst("harpsichord", "Harpsichord", "Keys",
                  "vcsl", "An English harpsichord, normal register, with its release noise on key up.",
                  ["harpsichord", "baroque", "keys", "plucked"], "keys", [48, 55, 60, 64, 67, 72],
                  globals_=dict(ampRelease=120.0),
                  groups={"Release": dict(trigger="release")})
    pre = "Chordophones/Zithers/Harpsichord, English/"
    melodic_from_names(harpsi, trees, "vcsl", pre + "Sustains/Normal/", r"_Sus_(?P<note>[A-G]#?-?\d)_(?P<layer>rr1)\.wav$",
                       ["rr1"], 72, "VCSL (C3 = 60)", "Sustain")
    melodic_from_names(harpsi, trees, "vcsl", pre + "Releases/Normal/", r"_Rel_(?P<note>[A-G]#?-?\d)_(?P<layer>rr1)\.wav$",
                       ["rr1"], 72, "VCSL (C3 = 60)", "Release")
    insts.append(harpsi)

    organ = Inst("chamber-organ", "Chamber Organ", "Keys", "vsco",
                 "A pipe organ, its loud registration, looped for endless sustain.",
                 ["organ", "pipe", "church", "sustain"], "sustain", [48, 55, 60, 64, 67],
                 loop="auto", globals_=dict(ampAttack=8.0, ampRelease=250.0))
    organ.sources.add("vsco-sfz")
    from_sfz(organ, cache, "vsco-sfz", "OrganLoud.sfz", "vsco")
    insts.append(organ)

    vibes = Inst("vibraphone", "Vibraphone", "Mallets", "vcsl",
                 "Vibraphone: soft mallets for the two lower layers, hard mallets on top.",
                 ["vibraphone", "mallets", "jazz"], "mallets", [60, 64, 67, 71],
                 globals_=dict(ampRelease=450.0))
    pre = "Idiophones/Struck Idiophones/Vibraphone/"
    roots = None
    for layer_dir, pattern, layer_name, vel in (
            ("Soft Mallets/", r"Vibes_soft_(?P<note>[A-G]#?\d)_v1_rr\d_Main", "soft v1", velocity_layers(3)[0]),
            ("Soft Mallets/", r"Vibes_soft_(?P<note>[A-G]#?\d)_v2_rr\d_Main", "soft v2", velocity_layers(3)[1]),
            ("Hard Mallets/", r"Vibes_hard_(?P<note>[A-G]#?\d)_v3_rr\d_Main", "hard v3", velocity_layers(3)[2])):
        files = {}
        for path in tree_files(trees, "vcsl", pre + layer_dir):
            m = re.search(pattern, path)
            if m:
                files.setdefault(note_key(m.group("note"), 72), path)
        ranges = key_ranges(files)
        for key, path in sorted(files.items()):
            vibes.add("vcsl", path, key, key, f"VCSL (C3 = 60), {layer_name}: the file name's note", ranges[key], vel)
    insts.append(vibes)

    marimba = Inst("marimba", "Marimba", "Mallets", "vcsl", "A five-octave marimba, three dynamics.",
                   ["marimba", "mallets", "wood"], "mallets", [60, 64, 67, 72],
                   globals_=dict(ampRelease=300.0))
    melodic_from_names(marimba, trees, "vcsl", "Idiophones/Struck Idiophones/Marimba/",
                       r"Outrigger_(?P<note>[A-G]#?\d)_(?P<layer>soft|med|loud)_\d+\.wav$", ["soft", "med", "loud"],
                       72, "VCSL (C3 = 60)")
    insts.append(marimba)

    glock = Inst("glockenspiel", "Glockenspiel", "Mallets", "vcsl", "Glockenspiel, three dynamics.",
                 ["glockenspiel", "bells", "mallets"], "mallets", [84, 88, 91, 96],
                 globals_=dict(ampRelease=900.0))
    melodic_from_names(glock, trees, "vcsl", "Idiophones/Struck Idiophones/Glockenspiel/",
                       r"glock_(?P<layer>soft|medium|loud)_(?P<note>[A-G]#?\d)_\d+\.wav$", ["soft", "medium", "loud"],
                       72, "VCSL (C3 = 60)")
    insts.append(glock)

    harp = Inst("concert-harp", "Concert Harp", "Strings", "vcsl",
                "Concert harp, a soft and a loud pluck, left to ring.",
                ["harp", "plucked", "strings", "orchestral"], "mallets", [48, 55, 60, 64, 67, 72],
                globals_=dict(ampRelease=2500.0))
    # Two layers: the softest of mf, mp and p below velocity 65, f above; a note with one dynamic plays it on both.
    notes = {}
    for path in tree_files(trees, "vcsl", "Chordophones/Composite Chordophones/Concert Harp/"):
        m = re.search(r"KSHarp_(?P<note>[A-G]#?\d)_(?P<dyn>p|mp|mf|f)\d\.wav$", path)
        if m:
            notes.setdefault(note_key(m.group("note"), 60), {}).setdefault(m.group("dyn"), path)
    ranges = key_ranges(notes)
    for key, dyns in sorted(notes.items()):
        soft = next((dyns[d] for d in ("mf", "mp", "p") if d in dyns), dyns.get("f"))
        loud = dyns.get("f", soft)
        for path, vel in ((soft, (1, 64)), (loud, (65, 127))):
            harp.add("vcsl", path, key, key, "VCSL (C4 = 60): the file name's note", ranges[key], vel)
    insts.append(harp)

    strings = Inst("chamber-strings", "Chamber Strings", "Strings", "vsco",
                   "Cello, viola and violin sections with vibrato, split across the keys: cellos to E2, violas to E3, violins above.",
                   ["strings", "ensemble", "orchestral", "sustain"], "sustain", [48, 55, 60, 64, 67],
                   loop="auto", globals_=dict(ampAttack=40.0, ampRelease=450.0))
    strings.sources.add("vsco-sfz")
    for program, group, lo, hi in (("CelloEnsSusVib.sfz", "Cellos", 0, 52), ("ViolaEnsSusVib.sfz", "Violas", 53, 64),
                                   ("ViolinEnsSusVib.sfz", "Violins", 65, 127)):
        from_sfz(strings, cache, "vsco-sfz", program, "vsco", group,
                 key_filter=lambda a, b, lo=lo, hi=hi: (max(a, lo), min(b, hi)))
    insts.append(strings)

    for slug, name, category, program, desc, kw, chord in (
            ("flute", "Flute", "Winds", "FluteSusNV.sfz", "Concert flute, sustained without vibrato, two dynamics.",
             ["flute", "woodwind", "orchestral"], [72, 76, 79, 84]),
            ("clarinet", "Clarinet", "Winds", "ClarinetSus.sfz", "B-flat clarinet, sustained, three dynamics.",
             ["clarinet", "woodwind", "orchestral"], [60, 64, 67, 72]),
            ("french-horn", "French Horn", "Brass", "FHornSus.sfz", "French horn, sustained, up to four dynamics.",
             ["horn", "brass", "orchestral"], [48, 55, 60, 64]),
            ("trumpet", "Trumpet", "Brass", "TrumpetSus.sfz", "B-flat trumpet, sustained, two dynamics.",
             ["trumpet", "brass", "orchestral"], [60, 64, 67, 72])):
        inst = Inst(slug, name, category, "vsco", desc, kw, "solo", chord, loop="auto",
                    globals_=dict(ampAttack=15.0, ampRelease=300.0))
        inst.sources.add("vsco-sfz")
        from_sfz(inst, cache, "vsco-sfz", program, "vsco")
        insts.append(inst)

    vocal = Inst("vocal-ah", "Vocal Ah", "Choir & Pad", "vocal",
                 "One voice singing a long open a, looped: a soft vocal pad.",
                 ["voice", "vocal", "pad", "sustain"], "sustain", [43, 50, 55, 59],
                 loop="auto", globals_=dict(ampAttack=120.0, ampRelease=600.0))
    program = "Programs/modules/t1/vowel_sustain_a.sfz"
    vocal.texts.append(("vocal", program))
    keys, tunes = {}, {}
    for r in sfz_regions(text_of(cache, "vocal", program)):
        keys.setdefault(resolve("Programs/x.sfz", r["sample"]), int(r["pitch_keycenter"]))
        tunes.setdefault(resolve("Programs/x.sfz", r["sample"]), region_tune(r))
    # The voice sings an octave below the program's keycenter (vowel_a_eb3 has its fundamental at 79 Hz, Eb2 = 39;
    # the tracker agrees on 19 of 20 zones): its roots go down an octave, so a key plays the pitch it names.
    ranges = key_ranges([k - 12 for k in keys.values()])
    for path, root in sorted(keys.items(), key=lambda kv: kv[1]):
        vocal.add("vocal", path, root - 12, root, f"{program}: pitch_keycenter and tune, an octave down (sung pitch)",
                  ranges[root - 12], (1, 127), fine_tune=tunes[path])
    insts.append(vocal)

    pad = Inst("cosmonaut-pad", "Cosmonaut Pad", "Choir & Pad", "cosmonaut",
               "Every stop of a transistor organ at once, looped, with a slow attack and release: a warm analogue pad.",
               ["pad", "synth", "organ", "analogue"], "sustain", [48, 55, 60, 64, 67],
               loop="auto", globals_=dict(ampAttack=450.0, ampRelease=1800.0, filter1Cutoff=7000.0),
               voice=dict(filter1="lowpass"))
    program = "Programs/mappings/unitra_all.sfz"
    pad.texts.append(("cosmonaut", program))
    keys = {}
    for r in sfz_regions(text_of(cache, "cosmonaut", program)):
        region_tune(r)
        keys.setdefault(resolve("Programs/x.sfz", r["sample"]), int(r["pitch_keycenter"]))
    ranges = key_ranges(keys.values())
    for path, root in sorted(keys.items(), key=lambda kv: kv[1]):
        pad.add("cosmonaut", path, root, root, f"{program}: pitch_keycenter", ranges[root], (1, 127))
    insts.append(pad)

    insts.append(drum_kit(trees))
    insts.append(hand_percussion(trees))
    return insts


def drum_kit(trees):
    kit = Inst("studio-kit", "Studio Kit", "Drums", "virtuosity",
               "A natural acoustic kit through one stereo mid-distance pair, General MIDI keys; the closed and pedal hats choke the open one.",
               ["drums", "kit", "acoustic", "gm"], "drums", [36, 38, 42, 49], pitched=False, crop_db=-70.0,
               globals_=dict(ampRelease=2000.0),
               groups={"Kick": {}, "Snare": {}, "Hats closed": dict(chokeClass=1), "Hat open": dict(chokedBy=[1]),
                       "Toms": {}, "Cymbals": {}})
    base = "Samples/mid/"
    # (key, group, folder, stem, chosen velocity layers soft to loud, round robins kept)
    pieces = [
        (36, "Kick", "kick", "mid_kick_snon", [1, 2, 3, 4], 2),
        (38, "Snare", "snare", "mid_snare_center", [9, 18, 27, 36], 1),
        (37, "Snare", "snare", "mid_snare_crossstick", [4, 8, 12, 16], 1),
        (40, "Snare", "snare", "mid_snare_rimshot", [3, 6, 9, 12], 1),
        (42, "Hats closed", "hh", "mid_hh_closed", [1, 2, 3, 4], 2),
        (44, "Hats closed", "hh", "mid_hh_pedal", [1, 2, 3, 4], 1),
        (46, "Hat open", "hh", "mid_hh_open", [1, 2, 3, 4], 1),
        (45, "Toms", "ltom", "mid_ltom_center", [4, 8, 12, 16], 1),
        (48, "Toms", "htom", "mid_htom_center", [4, 8, 12, 16], 1),
        (49, "Cymbals", "crash", "mid_crash_crash", [1, 2, 3], 2),
        (51, "Cymbals", "ride", "mid_ride_ride", [1, 2, 3], 2),
        (53, "Cymbals", "ride", "mid_ride_bell", [1, 2, 3], 1),
        (55, "Cymbals", "flatride", "mid_flatride_crash", [1, 2, 3, 4], 1),
    ]
    present = set(tree_files(trees, "virtuosity", base))
    for key, group, folder, stem, layers, rrs in pieces:
        avail = sorted({int(m.group(1)) for p in present if (m := re.search(re.escape(stem) + r"_vl(\d+)", p))})
        chosen = [v for v in layers if v in avail] or avail[-len(layers):]
        vels = velocity_layers(len(chosen))
        for i, v in enumerate(chosen):
            for rr in range(1, rrs + 1):
                cands = [p for p in (f"{base}{folder}/{stem}_vl{v}_rr{rr}.flac", f"{base}{folder}/{stem}_vl{v}.flac")
                         if p in present]
                if not cands:
                    continue
                kit.add("virtuosity", cands[0], key, key, f"General MIDI drum key for {stem}", (key, key), vels[i],
                        group, rr=(rr, rrs) if rrs > 1 else None)
    return kit


def hand_percussion(trees):
    perc = Inst("hand-percussion", "Hand Percussion", "Percussion", "vcsl",
                "Bongos, congas, shakers, tambourine, claves, cowbell, woodblocks, agogo, cabasa, guiro and claps on their General MIDI keys.",
                ["percussion", "latin", "hand", "gm"], "percussion", [60, 63, 54, 70], pitched=False, crop_db=-70.0,
                globals_=dict(ampRelease=800.0))
    s = "Idiophones/Struck Idiophones/"
    m = "Membranophones/Struck Membranophones/"
    # (key, folder, regex with group `layer` (velocity order soft to loud) and optional `rr`, layers)
    pieces = [
        (39, s + "Claps/", r"^Clap_rr(?P<rr>[1-4])\.wav$", None),
        (54, s + "Tambourine 1/", r"^Tamb1_Hit_(?P<layer>v[12])_rr1_Mid\.wav$", ["v1", "v2"]),
        (56, s + "Cowbells/", r"^Cowbell1_Hit_(?P<layer>v[234])_rr1_Mid\.wav$", ["v2", "v3", "v4"]),
        (60, m + "Bongos/", r"^BongoH_Hit1_(?P<layer>v[123])_rr(?P<rr>[12])_Mid\.wav$", ["v1", "v2", "v3"]),
        (61, m + "Bongos/", r"^BongoL_Hit1_(?P<layer>v[123])_rr(?P<rr>[12])_Mid\.wav$", ["v1", "v2", "v3"]),
        (62, m + "Conga/", r"^Quinto_HitFM1_(?P<layer>v[12])_rr(?P<rr>[12])_Sum\.wav$", ["v1", "v2"]),
        (63, m + "Conga/", r"^Conga_HitN_(?P<layer>v[123])_rr(?P<rr>[12])_Sum\.wav$", ["v1", "v2", "v3"]),
        (64, m + "Conga/", r"^Tumba_HitN_(?P<layer>v[1234])_rr(?P<rr>[12])_Sum\.wav$", ["v1", "v2", "v3", "v4"]),
        (67, s + "Agogo Bells/", r"^Agogo_High_(?P<layer>v[123])_rr1_Mid\.wav$", ["v1", "v2", "v3"]),
        (68, s + "Agogo Bells/", r"^Agogo_Low_(?P<layer>v[12])_rr1_Mid\.wav$", ["v1", "v2"]),
        (69, s + "Cabasa/", r"^Cabasa1_Hit_rr(?P<rr>[12])_Mid\.wav$", None),
        (70, s + "Shaker, Small/", r"^Mid_ShakerDouble_Down_rr(?P<rr>[12])\.wav$", None),
        (73, s + "Guiro/", r"^Guiro_Hit_rr(?P<rr>[12])_Mid\.wav$", None),
        (74, s + "Guiro/", r"^Guiro_Med_rr1_Mid\.wav$", None),
        (75, s + "Claves/", r"^Claves1_Hit_(?P<layer>v[123])_rr1_Mid\.wav$", ["v1", "v2", "v3"]),
        (76, s + "Woodblock/", r"^wood_click_(?P<layer>pp|mp|ff)(_rr1)?\.wav$", ["pp", "mp", "ff"]),
        (77, s + "Woodblock/", r"^wood_click3_(?P<layer>vl[12])\.wav$", ["vl1", "vl2"]),
    ]
    for key, folder, pattern, layers in pieces:
        files = [p for p in tree_files(trees, "vcsl", folder) if "/" not in p[len(folder):]]
        hits = [(re.search(pattern, os.path.basename(p)), p) for p in files]
        hits = [(mm, p) for mm, p in hits if mm]
        rrs = sorted({mm.groupdict().get("rr") or "1" for mm, _ in hits})
        vels = velocity_layers(len(layers)) if layers else [(1, 127)]
        for mm, p in hits:
            i = layers.index(mm.group("layer")) if layers else 0
            rr = mm.groupdict().get("rr") or "1"
            perc.add("vcsl", p, key, key, "General MIDI percussion key", (key, key), vels[i],
                     rr=(rrs.index(rr) + 1, len(rrs)) if len(rrs) > 1 else None)
    return perc

# ------------------------------------------------------------------------------------------------
# Fetch


def load_trees(cache, fetch=True):
    trees = {}
    for key, s in SOURCES.items():
        path = os.path.join(cache, "src", key, "tree.json")
        if not os.path.exists(path):
            if not fetch:
                raise SystemExit(f"{path} missing: run fetch first")
            os.makedirs(os.path.dirname(path), exist_ok=True)
            data = get(f"https://api.github.com/repos/{s['repo']}/git/trees/{s['commit']}?recursive=1")
            tree = json.loads(data)
            if tree.get("truncated"):
                raise SystemExit(f"{s['repo']}: the tree listing is truncated")
            with open(path, "wb") as f:
                f.write(data)
        with open(path) as f:
            trees[key] = json.load(f)
    return trees


def read_lock():
    lock = {}
    if os.path.exists(LOCK):
        with open(LOCK) as f:
            for line in f.read().splitlines()[1:]:
                source, path, size, sha1, sha256 = line.split("\t")
                lock[(source, path)] = (int(size), sha1, sha256)
    return lock


def write_lock(lock):
    with open(LOCK, "w", newline="\n") as f:
        f.write("source\tpath\tsize\tgit_blob_sha1\tsha256\n")
        for (source, path), (size, sha1, sha256) in sorted(lock.items()):
            f.write(f"{source}\t{path}\t{size}\t{sha1}\t{sha256}\n")


def fetch_file(cache, trees, lock, source, path):
    s = SOURCES[source]
    blobs = {t["path"]: t for t in trees[source]["tree"] if t["type"] == "blob"}
    if path not in blobs:
        raise SystemExit(f"{source}: {path} is not in {s['repo']} at {s['commit']}")
    dest = os.path.join(cache, "src", source, path)
    if not (os.path.exists(dest) and git_blob_sha1(dest) == blobs[path]["sha"]):
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        get(f"https://raw.githubusercontent.com/{s['repo']}/{s['commit']}/{urllib.parse.quote(path)}", dest)
        if git_blob_sha1(dest) != blobs[path]["sha"]:
            os.remove(dest)
            raise SystemExit(f"{source}: {path} does not match its git blob SHA-1")
    sha256 = file_sha256(dest)
    entry = (os.path.getsize(dest), blobs[path]["sha"], sha256)
    if (source, path) in lock and lock[(source, path)] != entry:
        raise SystemExit(f"{source}: {path} differs from sources.lock.tsv")
    lock[(source, path)] = entry
    return dest


PROGRAMS = [("osiris", "Programs/modules/mappings/uc_mica_vl1_map.sfz"),
            ("osiris", "Programs/modules/mappings/uc_mica_vl2_map.sfz"),
            ("osiris", "Programs/01-natural.sfz"),
            ("vsco-sfz", "OrganLoud.sfz"), ("vsco-sfz", "CelloEnsSusVib.sfz"), ("vsco-sfz", "ViolaEnsSusVib.sfz"),
            ("vsco-sfz", "ViolinEnsSusVib.sfz"), ("vsco-sfz", "FluteSusNV.sfz"), ("vsco-sfz", "ClarinetSus.sfz"),
            ("vsco-sfz", "FHornSus.sfz"), ("vsco-sfz", "TrumpetSus.sfz"),
            ("vocal", "Programs/modules/t1/vowel_sustain_a.sfz"),
            ("cosmonaut", "Programs/mappings/unitra_all.sfz"),
            ("virtuosity", "Programs/06-mid-mic.sfz"), ("virtuosity", "Programs/keymaps/keymap.sfz")]


def cmd_fetch(args, slugs=None):
    """Licences, programs and trees always; the sample files of every instrument, or of `slugs` only."""
    cache = cache_dir(args)
    os.makedirs(os.path.join(cache, "src"), exist_ok=True)
    trees = load_trees(cache)
    lock = read_lock()
    try:
        for key, s in SOURCES.items():
            for path in filter(None, (s["licence"], s["readme"])):
                fetch_file(cache, trees, lock, key, path)
            text = text_of(cache, key, s["licence"])
            if not all(m in text for m in CC0_MARKERS):
                raise SystemExit(f"{key}: {s['licence']} is not the CC0 1.0 legal code")
        for source, path in PROGRAMS:
            fetch_file(cache, trees, lock, source, path)
        insts = [i for i in build_set(cache, trees) if slugs is None or i.slug in slugs]
        files = sorted({(z["source"], z["path"]) for i in insts for z in i.zones})
        blobs = {k: {t["path"]: t.get("size", 0) for t in trees[k]["tree"] if t["type"] == "blob"} for k in trees}
        need = sum(blobs[s][p] for s, p in files if not os.path.exists(os.path.join(cache, "src", s, p)))
        free = shutil.disk_usage(cache).free
        print(f"fetch: {len(files)} sample files, {need / 1e6:.0f} MB to download, {free / 1e9:.1f} GB free")
        if free - need < FREE_SPACE_FLOOR:
            raise SystemExit("not enough disk space: shrink the set (README.md, Size)")
        for n, (source, path) in enumerate(files, 1):
            fetch_file(cache, trees, lock, source, path)
            if n % 50 == 0:
                print(f"  {n}/{len(files)}")
                write_lock(lock)
    finally:
        write_lock(lock)
    print(f"fetch: done; {LOCK}")
    return files


def prune(cache, files):
    """Deletes fetched sample files again (--prune: the disk keeps its floor; a later fetch checks them against the lock)."""
    for source, path in files:
        try:
            os.remove(os.path.join(cache, "src", source, path))
        except FileNotFoundError:
            pass

# ------------------------------------------------------------------------------------------------
# Specs: what AgateContent reads (main.cpp, Spec).

DEMOS = {
    # (bpm, notes: [key offset from the phrase's centre, start beat, length in beats, velocity])
    "keys": (84, [[-12, 0, 4, 70], [-5, 0, 4, 60], [0, 0, 4, 64], [4, 0, 4, 66], [7, 1, 1, 80], [12, 2, 2, 90],
                  [-15, 4, 4, 72], [-8, 4, 4, 58], [-3, 4, 4, 60], [0, 4, 4, 62], [4, 5, 1, 84], [9, 6, 2, 96],
                  [-7, 8, 4, 74], [-3, 8, 4, 60], [0, 8, 4, 62], [5, 8, 4, 64], [9, 9, 1, 88], [12, 10, 2, 100],
                  [-5, 12, 4, 80], [-1, 12, 4, 66], [2, 12, 4, 68], [7, 12, 4, 70], [14, 13, 1, 110], [12, 14, 2, 127]]),
    "mallets": (100, [[k, i * 0.5, 0.5, 60 + (i * 5) % 60] for i, k in enumerate([0, 4, 7, 12, 16, 19, 24, 19, 16, 12, 7, 4,
                                                                                  -3, 0, 4, 9, 12, 16, 21, 16, 12, 9, 4, 0])]
                + [[-12, 12, 4, 90], [0, 12, 4, 100], [4, 12, 4, 110], [7, 12, 4, 127]]),
    "sustain": (72, [[0, 0, 2, 70], [2, 2, 2, 80], [4, 4, 2, 90], [7, 6, 3, 100], [5, 9, 1, 80], [4, 10, 2, 72],
                     [-12, 12, 4, 60], [-5, 12, 4, 70], [0, 12, 4, 80], [4, 12, 4, 100]]),
    "solo": (80, [[0, 0, 1, 60], [2, 1, 1, 70], [4, 2, 1, 80], [5, 3, 1, 90], [7, 4, 2, 110], [5, 6, 1, 90],
                  [4, 7, 1, 80], [2, 8, 1, 70], [0, 9, 3, 40], [0, 12, 4, 127]]),
}


def drum_demo():
    notes = []
    for bar in range(4):
        b = bar * 4
        for i in range(8):
            notes.append([42, b + i * 0.5, 0.25, 70 if i % 2 else 100])
        notes += [[36, b, 0.5, 110], [36, b + 2.5, 0.5, 90], [38, b + 1, 0.5, 105], [38, b + 3, 0.5, 115]]
    notes += [[48, 15, 0.25, 100], [48, 15.25, 0.25, 90], [45, 15.5, 0.25, 110], [45, 15.75, 0.25, 120],
              [36, 16, 1, 127], [49, 16, 4, 120], [46, 2, 0.5, 90], [44, 2.5, 0.5, 80], [51, 8, 0.5, 90],
              [53, 9, 0.5, 100], [37, 10, 0.5, 90], [40, 11, 0.5, 120]]
    return 100, notes


def perc_demo():
    notes = []
    for bar in range(4):
        b = bar * 4
        for i in range(16):
            notes.append([70, b + i * 0.25, 0.25, 60 if i % 2 else 90])
        notes += [[60, b, 0.5, 90], [61, b + 0.75, 0.5, 80], [60, b + 1.5, 0.5, 100], [63, b + 2, 0.5, 100],
                  [62, b + 2.5, 0.5, 80], [64, b + 3, 0.5, 110], [64, b + 3.5, 0.5, 90], [75, b + 0.5, 0.25, 90],
                  [75, b + 2.5, 0.25, 90], [56, b, 0.25, 90 if bar % 2 else 70]]
    notes += [[54, 4, 0.5, 100], [67, 8, 0.5, 90], [68, 8.5, 0.5, 90], [69, 9, 0.5, 90], [73, 10, 1, 100],
              [74, 11, 1, 90], [76, 12, 0.5, 100], [77, 12.5, 0.5, 100], [39, 13, 0.5, 110], [39, 15, 0.5, 120]]
    return 108, notes


def demo_events(inst):
    roots = sorted(z["root"] for z in inst.zones)
    if inst.demo == "drums":
        bpm, notes = drum_demo()
    elif inst.demo == "percussion":
        bpm, notes = perc_demo()
    else:
        bpm, rel = DEMOS[inst.demo]
        lo = min(z["keyLo"] for z in inst.zones)
        hi = max(z["keyHi"] for z in inst.zones)
        span_lo, span_hi = min(n[0] for n in rel), max(n[0] for n in rel)
        centre = statistics.median(roots)
        centre = int(round(centre / 12.0) * 12)
        centre = max(lo - span_lo, min(hi - span_hi, centre))
        notes = [[centre + k, s, d, v] for k, s, d, v in rel]
    return dict(bpm=bpm, notes=[[int(k), float(s), float(d), int(v)] for k, s, d, v in notes])


def spec_of(inst, cache):
    groups = []
    for z in inst.zones:
        if z["group"] not in [g["name"] for g in groups]:
            groups.append(dict(name=z["group"], **inst.groups.get(z["group"], {}), zones=[]))
        g = next(g for g in groups if g["name"] == z["group"])
        zone = {k: v for k, v in z.items() if k not in ("source", "path", "group")}
        zone["file"] = os.path.join(cache, "src", z["source"], z["path"])
        zone["source"] = f"{SOURCES[z['source']]['repo']}@{SOURCES[z['source']]['commit'][:12]}:{z['path']}"
        if "loop" not in zone:
            zone["loop"] = inst.loop
        g["zones"].append(zone)
    main = sorted(inst.sources - {"vsco-sfz"})[0] if inst.source == "vsco-sfz" else inst.source
    return dict(
        slug=inst.slug, name=inst.name, category=inst.category, description=inst.description,
        keywords=inst.keywords, author="Myzel Audio", licence=cc0_licence(main),
        pitched=inst.pitched, cropDb=inst.crop_db, globals=inst.globals, voice=inst.voice,
        chord=inst.chord, demo=demo_events(inst), groups=groups,
        programs=[f"{SOURCES[s]['repo']}@{SOURCES[s]['commit'][:12]}:{p}" for s, p in inst.texts])


def quick_loop_spec():
    """The sliced loop for Quick: a two-bar groove the Studio Kit plays at 96 BPM, rendered by Agate."""
    notes = []
    for bar in range(2):
        b = bar * 4
        for i in range(8):
            notes.append([42, b + i * 0.5, 0.25, 96 if i % 2 == 0 else 64])
        notes += [[36, b, 0.25, 120], [36, b + 1.75, 0.25, 90], [36, b + 2.5, 0.25, 110], [38, b + 1, 0.25, 118],
                  [38, b + 3, 0.25, 122], [38, b + 3.75, 0.25, 60]]
    notes += [[46, 7.5, 0.5, 90]]
    return dict(slug="kit-loop", name="Kit Loop 96", category="Loops",
                description="Two bars of the Studio Kit at 96 BPM, sliced on its transients in Quick: play the slices from C1, or drag the pattern out.",
                keywords=["loop", "drums", "slices", "quick"], author="Myzel Audio", licence=cc0_licence("virtuosity"),
                kit="studio-kit", bpm=96, beats=8, notes=notes, chord=[36, 37, 38, 39],
                demo=dict(bpm=96, notes=[[36 + i, i * 0.5, 0.5, 110] for i in range(16)]
                          + [[36, 8 + i * 0.5, 0.5, 110] for i in range(0)]))


def cmd_specs(args):
    cache = cache_dir(args)
    trees = load_trees(cache, fetch=False)
    insts = build_set(cache, trees)
    folder = os.path.join(cache, "specs")
    shutil.rmtree(folder, ignore_errors=True)
    os.makedirs(folder)
    order = []
    for inst in insts:
        with open(os.path.join(folder, inst.slug + ".json"), "w") as f:
            json.dump(spec_of(inst, cache), f, indent=1)
        order.append(inst.slug)
    with open(os.path.join(folder, "kit-loop.json"), "w") as f:
        json.dump(quick_loop_spec(), f, indent=1)
    order.append("kit-loop")
    with open(os.path.join(folder, "order.txt"), "w") as f:
        f.write("\n".join(order) + "\n")
    for inst in insts:
        print(f"  {inst.slug:18} {len(inst.zones):4} zones, groups {len({z['group'] for z in inst.zones})}")
    print(f"specs: {len(order)} instruments -> {folder}")

# ------------------------------------------------------------------------------------------------
# Build: AgateContent per instrument, the Quick loop, the pack, the check


def run(cmd):
    print("  $ " + " ".join(cmd))
    r = subprocess.run(cmd)
    if r.returncode != 0:
        raise SystemExit(f"failed ({r.returncode}): {' '.join(cmd)}")


def write_pack_texts(cache, stage, order, specs):
    lic = os.path.join(stage, "Licences")
    shutil.rmtree(lic, ignore_errors=True)
    os.makedirs(lic)
    used = sorted({s for spec in specs.values() for s in spec_sources(spec)})
    lines = [f"# {PACK_NAME} {PACK_VERSION}: attribution", "",
             "Every recording in this pack is dedicated to the public domain under CC0 1.0 Universal by its",
             "authors. CC0 asks for no credit; we give it anyway, with thanks:", ""]
    for key in used:
        s = SOURCES[key]
        lines.append(f"- **{s['title']}** by {s['by']}: <{s['url']}> (CC0 1.0; commit `{s['commit'][:12]}` of "
                     f"`{s['repo']}`). Instruments: "
                     + ", ".join(specs[o]["name"] for o in order if key in spec_sources(specs[o])) + ".")
    lines += ["", "The samples were trimmed, looped and converted to FLAC by Agate's own analysis and the script",
              "`plugins/agate/tools/content/factory.py` in the Myzel Audio repository; the mapping, levels and",
              "settings are Myzel Audio's, and are CC0 1.0 as well.",
              "", "The CC0 1.0 legal code: `CC0-1.0.txt` beside this file, and",
              "<https://creativecommons.org/publicdomain/zero/1.0/legalcode>.", ""]
    with open(os.path.join(lic, "ATTRIBUTION.md"), "w") as f:
        f.write("\n".join(lines))
    shutil.copyfile(os.path.join(cache, "src", "vcsl", SOURCES["vcsl"]["licence"]), os.path.join(lic, "CC0-1.0.txt"))
    readme = [f"# {PACK_NAME} {PACK_VERSION}", "",
              "Agate's factory instruments: a free, separate download, built only from CC0 recordings.", "",
              "## Install", "",
              "Put this file, as it is, into Agate's factory folder; the Browser lists it under *Factory*, and",
              "each instrument opens from it without unpacking:", "",
              "- Linux: `~/.config/Myzel Audio/Agate/Factory/`",
              "- Windows: `%APPDATA%\\Myzel Audio\\Agate\\Factory\\`",
              "- macOS: `~/Library/Myzel Audio/Agate/Factory/`", "",
              "The instruments menu lists `.agate` files: to see these instruments there as well, unzip the pack",
              "into the same folder (it is an ordinary zip; the instruments find their samples beside them).", "",
              "## Instruments", ""]
    for o in order:
        readme.append(f"- **{specs[o]['name']}** ({specs[o]['category']}): {specs[o]['description']}")
    readme += ["", "Credits and licences: `ATTRIBUTION.md` and `CC0-1.0.txt` beside this file.", ""]
    with open(os.path.join(lic, "README.md"), "w") as f:
        f.write("\n".join(readme))
    return [os.path.join(lic, n) for n in ("README.md", "ATTRIBUTION.md", "CC0-1.0.txt")]


def spec_sources(spec):
    out = set()
    for g in spec.get("groups", []):
        for z in g["zones"]:
            repo, rest = z["source"].split("@", 1)
            commit = rest.split(":", 1)[0]
            out |= {k for k, s in SOURCES.items() if s["repo"] == repo and s["commit"].startswith(commit)}
    if spec.get("kit"):
        out.add("virtuosity")
    return out


def cmd_build(args):
    cache = cache_dir(args)
    tool = os.path.abspath(args.tool)
    specs_dir = os.path.join(cache, "specs")
    stage = os.path.join(cache, "stage")
    out = os.path.join(cache, "out")
    listening = args.listening or os.path.join(os.path.dirname(cache), "listening", "content")
    with open(os.path.join(specs_dir, "order.txt")) as f:
        order = f.read().split()
    only = set(args.only.split(",")) if args.only else None
    specs = {}
    for o in order:
        with open(os.path.join(specs_dir, o + ".json")) as f:
            specs[o] = json.load(f)
    if only is None and not args.resume:
        shutil.rmtree(stage, ignore_errors=True)
    os.makedirs(stage, exist_ok=True)
    os.makedirs(out, exist_ok=True)
    for o in order:
        if only and o not in only:
            continue
        if args.resume and os.path.exists(os.path.join(stage, o + ".agate")):
            continue
        spec = os.path.join(specs_dir, o + ".json")
        if specs[o].get("kit"):
            run([tool, "loop", spec, stage])
            continue
        files = cmd_fetch(args, {o}) if args.prune else None
        run([tool, "build", spec, stage])
        if files:
            prune(cache, files)
    licences = write_pack_texts(cache, stage, order, specs)
    pack = os.path.join(out, f"{PACK_NAME}.agatepack")
    run([tool, "pack", stage, pack, os.path.join(specs_dir, "order.txt")] + licences)
    size = os.path.getsize(pack)
    print(f"pack: {size / 1e6:.1f} MB (budget {SIZE_BUDGET / 1e6:.0f} MB)")
    if size > SIZE_BUDGET:
        raise SystemExit("the pack is over its size budget (README.md, Size)")
    if args.prune:
        shutil.rmtree(os.path.join(stage, "Samples"), ignore_errors=True)
    run([tool, "check", pack, specs_dir, out, listening])


def cmd_list(args):
    cache = cache_dir(args)
    trees = load_trees(cache, fetch=False)
    sizes = {k: {t["path"]: t.get("size", 0) for t in trees[k]["tree"] if t["type"] == "blob"} for k in trees}
    total = 0
    for inst in build_set(cache, trees):
        mb = sum(sizes[s][p] for s, p in {(z["source"], z["path"]) for z in inst.zones}) / 1e6
        total += mb
        print(f"{inst.slug:18} {inst.category:12} {len(inst.zones):4} zones {mb:7.1f} MB  {inst.name}")
    print(f"{'':18} {'':12} {'':4}       {total:7.1f} MB to download")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("command", choices=["fetch", "specs", "build", "all", "list"])
    p.add_argument("--cache")
    p.add_argument("--tool", help="the AgateContent executable")
    p.add_argument("--listening", help="where the demo renders go (default <cache>/../listening/content)")
    p.add_argument("--only", help="build: these instruments only (comma-separated slugs), into the existing stage")
    p.add_argument("--resume", action="store_true",
                   help="all, build: keep the stage and skip the instruments already built in it")
    p.add_argument("--prune", action="store_true",
                   help="all, build: fetch each instrument's samples just before building it and delete them after, "
                        "and the staged samples once packed (for a disk near its floor)")
    args = p.parse_args()
    if args.command == "fetch" or (args.command == "all" and not args.prune):
        cmd_fetch(args, set(args.only.split(",")) if args.only else None)
    elif args.command == "all":
        cmd_fetch(args, set())
    if args.command in ("specs", "all"):
        cmd_specs(args)
    if args.command in ("build", "all"):
        if not args.tool:
            raise SystemExit("--tool is needed")
        cmd_build(args)
    if args.command == "list":
        cmd_list(args)


if __name__ == "__main__":
    main()
