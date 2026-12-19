#!/usr/bin/env python3
"""Writes the SoundFont test files (src/formats/NOTES.md, Test material).

  soundfont/features.sf2   every generator, sample type and modulator case the importer maps or
                           reports, on short synthetic tones (CC0, ours)
  fluidr3/FluidR3_GS.sf3   FluidR3_GS.sf2 with each sample re-encoded as Ogg Vorbis (ffmpeg's
                           libvorbis), the SF3 layout FluidSynth reads: ifil 3.1, sample type flag
                           0x10, dwStart/dwEnd byte offsets into smpl, loops relative to the sample

Run from anywhere: python3 generate_soundfont.py. Needs ffmpeg with libvorbis for the SF3. The output
is deterministic for one ffmpeg build; the tests read the committed files, never this script.
"""

import math
import os
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))

# Generator numbers (SoundFont 2.04, section 8.1.2).
G = dict(startAddrsOffset=0, endAddrsOffset=1, startloopAddrsOffset=2, endloopAddrsOffset=3,
         startAddrsCoarseOffset=4, modLfoToPitch=5, vibLfoToPitch=6, modEnvToPitch=7, initialFilterFc=8,
         initialFilterQ=9, modLfoToFilterFc=10, modEnvToFilterFc=11, endAddrsCoarseOffset=12,
         modLfoToVolume=13, unused1=14, chorusEffectsSend=15, reverbEffectsSend=16, pan=17, delayModLFO=21,
         freqModLFO=22, delayVibLFO=23, freqVibLFO=24, delayModEnv=25, attackModEnv=26, holdModEnv=27,
         decayModEnv=28, sustainModEnv=29, releaseModEnv=30, keynumToModEnvHold=31, keynumToModEnvDecay=32,
         delayVolEnv=33, attackVolEnv=34, holdVolEnv=35, decayVolEnv=36, sustainVolEnv=37, releaseVolEnv=38,
         keynumToVolEnvHold=39, keynumToVolEnvDecay=40, instrument=41, keyRange=43, velRange=44,
         startloopAddrsCoarseOffset=45, keynum=46, velocity=47, initialAttenuation=48,
         endloopAddrsCoarseOffset=50, coarseTune=51, fineTune=52, sampleID=53, sampleModes=54,
         scaleTuning=56, exclusiveClass=57, overridingRootKey=58)


def chunk(cid, data):
    return cid + struct.pack('<I', len(data)) + data + (b'\0' if len(data) % 2 else b'')


def riff_list(kind, body):
    return chunk(b'LIST', kind + body)


def zstr(s):
    """An INFO string: NUL-terminated and padded to an even length (section 5.1; FluidSynth refuses odd ones)."""
    b = s.encode('latin-1') + b'\0'
    return b + (b'\0' if len(b) % 2 else b'')


def name20(s):
    return s.encode('latin-1')[:20].ljust(20, b'\0')


def gen_records(gens, terminal):
    """Ranges first (key, then velocity), the terminal generator last (section 7.5)."""
    out = []
    order = sorted(gens, key=lambda g: (0 if g[0] == G['keyRange'] else 1 if g[0] == G['velRange'] else
                                        3 if g[0] == terminal else 2))
    for oper, amount in order:
        if oper in (G['keyRange'], G['velRange']):
            out.append(struct.pack('<HBB', oper, amount[0], amount[1]))
        elif oper in (G['instrument'], G['sampleID']):
            out.append(struct.pack('<HH', oper, amount))
        else:
            out.append(struct.pack('<Hh', oper, amount))
    return out


def write_bank(path, samples, instruments, presets, version=(2, 1), smpl=None, name='Agate features',
               comment='', copyright_text=''):
    """samples: dicts name, start, end, loopStart, loopEnd, rate, root, correction, link, type.
    instruments / presets: dicts name, zones (list of (gens, mods)); presets add program, bank. A zone
    whose gens lack the terminal generator is a global zone and must come first."""
    info = chunk(b'ifil', struct.pack('<HH', *version)) + chunk(b'isng', b'EMU8000\0') + \
        chunk(b'INAM', zstr(name))
    if copyright_text:
        info += chunk(b'ICOP', zstr(copyright_text))
    if comment:
        info += chunk(b'ICMT', zstr(comment))
    sdta = chunk(b'smpl', smpl)

    def lists(items, terminal):
        hdr, bag, mod, gen = [], [], [], []
        for item in items:
            hdr.append(len(bag))
            for gens, mods in item['zones']:
                bag.append(struct.pack('<HH', len(gen), len(mod)))
                gen.extend(gen_records(gens, terminal))
                for m in mods:
                    mod.append(struct.pack('<HHhHH', *m))
        hdr.append(len(bag))
        bag.append(struct.pack('<HH', len(gen), len(mod)))
        gen.append(struct.pack('<HH', 0, 0))
        mod.append(b'\0' * 10)
        return hdr, b''.join(bag), b''.join(mod), b''.join(gen)

    pidx, pbag, pmod, pgen = lists(presets, G['instrument'])
    iidx, ibag, imod, igen = lists(instruments, G['sampleID'])
    phdr = b''.join(struct.pack('<20sHHHIII', name20(p['name']), p['program'], p['bank'], pidx[i], 0, 0, 0)
                    for i, p in enumerate(presets)) + struct.pack('<20sHHHIII', name20('EOP'), 0, 0, pidx[-1], 0, 0, 0)
    inst = b''.join(struct.pack('<20sH', name20(x['name']), iidx[i]) for i, x in enumerate(instruments)) + \
        struct.pack('<20sH', name20('EOI'), iidx[-1])
    shdr = b''.join(struct.pack('<20sIIIIIBbHH', name20(s['name']), s['start'], s['end'], s['loopStart'],
                                s['loopEnd'], s['rate'], s['root'], s['correction'], s['link'], s['type'])
                    for s in samples) + struct.pack('<20sIIIIIBbHH', name20('EOS'), 0, 0, 0, 0, 0, 0, 0, 0, 0)
    pdta = chunk(b'phdr', phdr) + chunk(b'pbag', pbag) + chunk(b'pmod', pmod) + chunk(b'pgen', pgen) + \
        chunk(b'inst', inst) + chunk(b'ibag', ibag) + chunk(b'imod', imod) + chunk(b'igen', igen) + chunk(b'shdr', shdr)
    body = b'sfbk' + riff_list(b'INFO', info) + riff_list(b'sdta', sdta) + riff_list(b'pdta', pdta)
    with open(path, 'wb') as f:
        f.write(b'RIFF' + struct.pack('<I', len(body)) + body)


# ---------------------------------------------------------------------------------------------
# The feature bank

RATE = 44100
LOOP = 4410                     # 0.1 s: 220 Hz is 22 periods, 4 kHz 400


def tone(freq, frames, amp=0.5):
    return [int(round(amp * 32767 * math.sin(2 * math.pi * freq * i / RATE))) for i in range(frames)]


def feature_bank(path):
    pcm = []
    samples = []

    def add(name, data, root, loop=None, correction=0, link=0, stype=1, rate=RATE):
        start = len(pcm)
        pcm.extend(data)
        end = len(pcm)
        pcm.extend([0] * 46)
        ls, le = (start + loop[0], start + loop[1]) if loop else (start, start)
        samples.append(dict(name=name, start=start, end=end, loopStart=ls, loopEnd=le, rate=rate, root=root,
                            correction=correction, link=link, type=stype))
        return len(samples) - 1

    # 0.25 s heads with a loop over the last 0.1 s; whole periods, so the loops are seamless.
    frames = 11025
    s220 = add('sine 220', tone(220, frames), 57, (frames - LOOP, frames))
    s4k = add('sine 4000', tone(4000, frames), 95, (frames - LOOP, frames))
    left = add('stereo L 220', tone(220, frames), 57, (frames - LOOP, frames), link=3, stype=4)
    right = add('stereo R 220', tone(220, frames, 0.25), 57, (frames - LOOP, frames), link=2, stype=2)
    tuned = add('sine 220 corr', tone(220, frames), 57, (frames - LOOP, frames), correction=-12)
    rom = add('rom sample', [0] * 64, 60, None, stype=0x8001)
    lone_left = add('lonely left', tone(220, frames), 57, (frames - LOOP, frames), link=99, stype=4)
    slow = add('sine 220 22k', [int(round(0.5 * 32767 * math.sin(2 * math.pi * 220 * i / 22050))) for i in range(5513)],
               57, (5513 - 2205, 5513), rate=22050)

    def kr(lo, hi=None):
        return (G['keyRange'], (lo, lo if hi is None else hi))

    looped = (G['sampleModes'], 1)
    instruments, presets = [], []

    def instrument(name, zones):
        instruments.append(dict(name=name, zones=zones))
        return len(instruments) - 1

    def preset(name, program, zones, bank=0):
        presets.append(dict(name=name, program=program, bank=bank, zones=zones))

    # 0 Level: initialAttenuation 0, 100, 200, 480 cB; pan; preset-level attenuation adds.
    i = instrument('Level', [
        ([kr(60), looped, (G['sampleID'], s220), (G['overridingRootKey'], 60)], []),
        ([kr(62), looped, (G['sampleID'], s220), (G['overridingRootKey'], 62), (G['initialAttenuation'], 100)], []),
        ([kr(64), looped, (G['sampleID'], s220), (G['overridingRootKey'], 64), (G['initialAttenuation'], 200)], []),
        ([kr(66), looped, (G['sampleID'], s220), (G['overridingRootKey'], 66), (G['initialAttenuation'], 480)], []),
        ([kr(68), looped, (G['sampleID'], s220), (G['overridingRootKey'], 68), (G['pan'], -250)], []),
    ])
    preset('Level', 0, [([(G['instrument'], i)], [])])
    preset('Level preset +60', 1, [([(G['initialAttenuation'], 60), (G['instrument'], i)], [])])

    # 2 Envelope: decays to 20 dB (one sustain level: Agate's decay curve is the instrument's), attack,
    # hold, delay and release; a global zone's release.
    i = instrument('Envelope', [
        ([(G['releaseVolEnv'], -1200)], []),
        ([kr(60), looped, (G['sampleID'], s220), (G['overridingRootKey'], 60), (G['decayVolEnv'], 0), (G['sustainVolEnv'], 200)], []),
        ([kr(64), looped, (G['sampleID'], s220), (G['overridingRootKey'], 64), (G['attackVolEnv'], -1200)], []),
        ([kr(66), looped, (G['sampleID'], s220), (G['overridingRootKey'], 66), (G['holdVolEnv'], -2400), (G['decayVolEnv'], -1200),
          (G['sustainVolEnv'], 200)], []),
        ([kr(68), looped, (G['sampleID'], s220), (G['overridingRootKey'], 68), (G['delayVolEnv'], -2400), (G['releaseVolEnv'], 0)], []),
        ([kr(70), looped, (G['sampleID'], s220), (G['overridingRootKey'], 70), (G['keynumToVolEnvDecay'], 100), (G['decayVolEnv'], 0),
          (G['sustainVolEnv'], 200)], []),
    ])
    preset('Envelope', 2, [([(G['instrument'], i)], [])])

    # 11 Envelope deep: a decay to silence (96 dB in FluidSynth), and one to 40 dB in a preset of its own.
    i = instrument('Envelope deep', [
        ([kr(62), looped, (G['sampleID'], s220), (G['overridingRootKey'], 62), (G['decayVolEnv'], 1200), (G['sustainVolEnv'], 1000)], []),
    ])
    preset('Envelope deep', 11, [([(G['instrument'], i)], [])])
    i = instrument('Envelope 40 dB', [
        ([kr(62), looped, (G['sampleID'], s220), (G['overridingRootKey'], 62), (G['decayVolEnv'], 0), (G['sustainVolEnv'], 417)], []),
    ])
    preset('Envelope 40 dB', 12, [([(G['instrument'], i)], [])])

    # 13 Envelope mixed: zones of one instrument decaying to different levels, which Agate approximates.
    i = instrument('Envelope mixed', [
        ([kr(60), looped, (G['sampleID'], s220), (G['overridingRootKey'], 60), (G['decayVolEnv'], 0), (G['sustainVolEnv'], 200)], []),
        ([kr(62), looped, (G['sampleID'], s220), (G['overridingRootKey'], 62), (G['decayVolEnv'], 1200), (G['sustainVolEnv'], 1000)], []),
    ])
    preset('Envelope mixed', 13, [([(G['instrument'], i)], [])])

    # 3 Pitch: coarse, fine, scale tuning, root override, the sample's correction, preset-level coarse.
    i = instrument('Pitch', [
        ([kr(60), looped, (G['sampleID'], s220), (G['coarseTune'], 7)], []),
        ([kr(62), looped, (G['sampleID'], s220), (G['fineTune'], -37)], []),
        ([kr(64, 72), looped, (G['sampleID'], s220), (G['overridingRootKey'], 64), (G['scaleTuning'], 50)], []),
        ([kr(74), looped, (G['sampleID'], s220), (G['overridingRootKey'], 69)], []),
        ([kr(76), looped, (G['sampleID'], tuned), (G['overridingRootKey'], 76)], []),
        ([kr(78), looped, (G['sampleID'], s220), (G['scaleTuning'], 0), (G['coarseTune'], -5), (G['overridingRootKey'], 50)], []),
        ([kr(80), looped, (G['sampleID'], slow), (G['overridingRootKey'], 80)], []),
    ])
    preset('Pitch', 3, [([(G['instrument'], i)], [])])
    preset('Pitch preset +12', 4, [([(G['coarseTune'], 12), (G['instrument'], i)], [])])

    # 5 Filter: cutoff and resonance on a 4 kHz tone and a 220 Hz one.
    i = instrument('Filter', [
        ([kr(60), looped, (G['sampleID'], s4k), (G['overridingRootKey'], 60), (G['initialFilterFc'], 9000)], []),
        ([kr(62), looped, (G['sampleID'], s4k), (G['overridingRootKey'], 62), (G['initialFilterFc'], 10000), (G['initialFilterQ'], 100)], []),
        ([kr(64), looped, (G['sampleID'], s4k), (G['overridingRootKey'], 64)], []),
        ([kr(66), looped, (G['sampleID'], s220), (G['overridingRootKey'], 66), (G['initialFilterFc'], 8000)], []),
    ])
    preset('Filter', 5, [([(G['instrument'], i)], [])])

    # 6 Stereo: a linked pair panned hard; a left without its partner.
    i = instrument('Stereo', [
        ([kr(60), looped, (G['sampleID'], left), (G['pan'], -500)], []),
        ([kr(60), looped, (G['sampleID'], right), (G['pan'], 500)], []),
        ([kr(62), looped, (G['sampleID'], lone_left)], []),
    ])
    preset('Stereo', 6, [([(G['instrument'], i)], [])])

    # 7 Positions: offsets, coarse offsets, loop offsets, release modes, no loop.
    i = instrument('Positions', [
        ([kr(60), (G['sampleModes'], 3), (G['sampleID'], s220), (G['startAddrsOffset'], 100), (G['startloopAddrsOffset'], 441),
          (G['endloopAddrsOffset'], -441)], []),
        ([kr(62), (G['sampleID'], s220), (G['endAddrsOffset'], -1000)], []),
        ([kr(64), (G['sampleModes'], 2), (G['sampleID'], s220)], []),
        ([kr(66), looped, (G['sampleID'], s220), (G['startloopAddrsOffset'], 9000)], []),
    ])
    preset('Positions', 7, [([(G['instrument'], i)], [])])

    # 8 Kit: exclusive classes (two hats choke each other), velocity layers, a preset-level key range.
    i = instrument('Kit', [
        ([kr(42), (G['velRange'], (1, 63)), (G['sampleID'], s220), (G['exclusiveClass'], 1)], []),
        ([kr(42), (G['velRange'], (64, 127)), (G['sampleID'], s4k), (G['exclusiveClass'], 1)], []),
        ([kr(46), (G['sampleID'], s220), (G['exclusiveClass'], 1)], []),
        ([kr(36), (G['sampleID'], s220)], []),
        ([kr(90), (G['sampleID'], s220)], []),
    ])
    preset('Kit', 0, [([kr(30, 60), (G['instrument'], i)], [])], bank=128)

    # 9 Modulation: both LFOs, the modulation envelope, file modulators that map.
    i = instrument('Modulation', [
        ([kr(60), looped, (G['sampleID'], s220), (G['modLfoToPitch'], 50), (G['freqModLFO'], -1200), (G['delayModLFO'], -2400),
          (G['modLfoToFilterFc'], 1200), (G['modLfoToVolume'], 30), (G['initialFilterFc'], 10000)], []),
        ([kr(62), looped, (G['sampleID'], s220), (G['vibLfoToPitch'], 20), (G['freqVibLFO'], 0)], []),
        ([kr(64), looped, (G['sampleID'], s220), (G['modEnvToPitch'], 1200), (G['modEnvToFilterFc'], -2400), (G['attackModEnv'], -1200),
          (G['decayModEnv'], 0), (G['sustainModEnv'], 500), (G['releaseModEnv'], -1200), (G['initialFilterFc'], 11000)],
         # CC 74 (linear, unipolar) → cutoff, 2400 cents; poly pressure → attenuation, concave.
         [(0x00CA, G['initialFilterFc'], 2400, 0, 0), (0x050A, G['initialAttenuation'], 480, 0, 0),
          # velocity → attenuation at half the default amount, replacing the default.
          (0x0502, G['initialAttenuation'], 480, 0, 0),
          # key → pan, bipolar; CC 2 → vibrato depth.
          (0x0203, G['pan'], 200, 0, 0), (0x0082, G['vibLfoToPitch'], 100, 0, 0)]),
    ])
    preset('Modulation', 9, [([(G['instrument'], i)], [])])

    # 10 Unsupported and ignored: one of each kind the report must list.
    i = instrument('Report', [
        ([(G['chorusEffectsSend'], 100), (G['reverbEffectsSend'], 100), (G['unused1'], 5)], []),
        ([kr(60), (G['sampleID'], s220), (G['velocity'], 100)], []),
        ([kr(62), (G['sampleID'], rom)], []),
        ([kr(64), (G['sampleID'], s220), (G['keynum'], 60)], []),
        ([kr(66), (G['sampleID'], s220), (G['keynumToVolEnvHold'], 50)], []),
        ([kr(68), (G['sampleID'], s220)],
         # pitch wheel sensitivity → pan, and velocity → decay time: neither maps.
         [(0x0010, G['pan'], 100, 0, 0), (0x0002, G['decayVolEnv'], 100, 0, 0)]),
        ([kr(70)], []),     # no sampleID and not first: ignored (section 7.9)
    ])
    preset('Report', 10, [([(G['startAddrsOffset'], 10), (G['instrument'], i)], [])])

    smpl = b''.join(struct.pack('<h', x) for x in pcm)
    write_bank(path, samples, instruments, presets, smpl=smpl, comment='Generated by generate_soundfont.py',
               copyright_text='CC0 1.0')


# ---------------------------------------------------------------------------------------------
# FluidR3_GS.sf3

def read_chunks(data, off, end):
    while off + 8 <= end:
        cid = data[off:off + 4]
        size = struct.unpack_from('<I', data, off + 4)[0]
        yield cid, off + 8, size
        off += 8 + size + (size & 1)


def to_sf3(src, dst):
    data = open(src, 'rb').read()
    lists = {}
    for cid, off, size in read_chunks(data, 12, len(data)):
        if cid == b'LIST':
            lists[data[off:off + 4]] = (off + 4, off + size)
    sub = {}
    for kind, (start, end) in lists.items():
        for cid, off, size in read_chunks(data, start, end):
            sub[(kind, cid)] = data[off:off + size]

    smpl = sub[(b'sdta', b'smpl')]
    shdr = sub[(b'pdta', b'shdr')]
    out_smpl = bytearray()
    records = []
    with tempfile.TemporaryDirectory() as tmp:
        for i in range(len(shdr) // 46 - 1):
            name, start, end, ls, le, rate, root, corr, link, stype = struct.unpack_from('<20sIIIIIBbHH', shdr, i * 46)
            raw = os.path.join(tmp, 'in.raw')
            ogg = os.path.join(tmp, 'out.ogg')
            with open(raw, 'wb') as f:
                f.write(smpl[2 * start:2 * end])
            subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 's16le', '-ar', str(rate), '-ac', '1', '-i', raw,
                            '-c:a', 'libvorbis', '-q:a', '4', '-map_metadata', '-1', '-fflags', '+bitexact',
                            '-flags:a', '+bitexact', ogg], check=True)
            encoded = open(ogg, 'rb').read()
            byte_start = len(out_smpl)
            out_smpl += encoded
            byte_end = len(out_smpl)
            # Loops count decoded frames from the sample's start (FluidSynth's SF3 reading).
            records.append(struct.pack('<20sIIIIIBbHH', name, byte_start, byte_end, ls - start, le - start, rate, root, corr, link,
                                       stype | 0x10))
    records.append(shdr[-46:])

    def rebuild(kind, order):
        body = b''
        for cid in order:
            if cid == b'smpl':
                body += chunk(cid, bytes(out_smpl))
            elif cid == b'shdr':
                body += chunk(cid, b''.join(records))
            elif cid == b'ifil' and kind == b'INFO':
                body += chunk(cid, struct.pack('<HH', 3, 1))
            elif (kind, cid) in sub:
                body += chunk(cid, sub[(kind, cid)])
        return riff_list(kind, body)

    info_order = [cid for (k, cid) in sub if k == b'INFO']
    pdta_order = [b'phdr', b'pbag', b'pmod', b'pgen', b'inst', b'ibag', b'imod', b'igen', b'shdr']
    body = b'sfbk' + rebuild(b'INFO', info_order) + rebuild(b'sdta', [b'smpl']) + rebuild(b'pdta', pdta_order)
    with open(dst, 'wb') as f:
        f.write(b'RIFF' + struct.pack('<I', len(body)) + body)


def main():
    os.makedirs(os.path.join(HERE, 'soundfont'), exist_ok=True)
    feature_bank(os.path.join(HERE, 'soundfont', 'features.sf2'))
    src = os.path.join(HERE, 'fluidr3', 'FluidR3_GS.sf2')
    if '--no-sf3' not in sys.argv:
        to_sf3(src, os.path.join(HERE, 'fluidr3', 'FluidR3_GS.sf3'))


if __name__ == '__main__':
    main()
