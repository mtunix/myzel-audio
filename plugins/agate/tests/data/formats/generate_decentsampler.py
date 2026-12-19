#!/usr/bin/env python3
"""Writes the Decent Sampler feature files of Agate's import tests (src/formats/NOTES.md, Test material).

    python3 -I generate_decentsampler.py

decentsampler/features/: Features.dspreset and its tones (CC0, generated here); every attribute the
importer maps, with the expectations in tests/formats/DecentSamplerTests.cpp written by hand from the
developer guide. decentsampler/features.dslibrary: a library zip (deflated, fixed dates) with
DSLibraryInfo.xml, a preset in a subfolder that reaches its samples through `..`, and a stored tone.
decentsampler/hostile-dotdot.dslibrary and hostile-absolute.dslibrary: entry names the zip layer refuses.
"""

import math
import os
import struct
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'decentsampler')
RATE = 22050
FRAMES = 5513  # 0.25 s


def wav(freq, frames=FRAMES, amp=0.5, loop=None):
    data = b''.join(struct.pack('<h', int(round(amp * 32767 * math.sin(2 * math.pi * freq * i / RATE)))) for i in range(frames))
    chunks = b'fmt ' + struct.pack('<IHHIIHH', 16, 1, 1, RATE, RATE * 2, 2, 16)
    if loop is not None:
        # smpl with one forward loop, end inclusive (the WAV convention).
        smpl = struct.pack('<9I', 0, 0, 1_000_000_000 // RATE, 60, 0, 0, 0, 1, 0)
        smpl += struct.pack('<6I', 0, 0, loop[0], loop[1], 0, 0)
        chunks += b'smpl' + struct.pack('<I', len(smpl)) + smpl
    chunks += b'data' + struct.pack('<I', len(data)) + data
    return b'RIFF' + struct.pack('<I', 4 + len(chunks)) + b'WAVE' + chunks


FEATURES = '''<?xml version="1.0" encoding="UTF-8"?>
<DecentSampler minVersion="1.0.0" madeUpRoot="x">
  <ui width="812" height="375"><tab name="main"><labeled-knob x="10" y="10" label="Tone"/></tab></ui>
  <groups attack="0.01" decay="0.5" sustain="0.8" release="0.3" volume="-6dB" globalPan="10" glideTime="0.05" glideMode="legato">
    <group name="Basics" volume="0.5" groupPan="-20" groupTuning="0.25">
      <sample path="Samples/tone220.wav" rootNote="57" loNote="50" hiNote="60" loVel="0" hiVel="100" volume="-3dB" pan="-50" start="10" end="4999"/>
      <sample path="Samples/tone220.wav" rootNote="57" loNote="61" hiNote="64" tuning="2.5" volume="0.25" attack="0.2" sustain="0.5"/>
      <sample path="Samples/tone440.wav" rootNote="69" loNote="65" hiNote="70" pitchKeyTrack="0" tuning="0.5" ampEnvAttack="0.4" attack="0.9"/>
      <sample path="Samples/tone440.wav" rootNote="69" loNote="71" hiNote="72" pitchKeyTrack="0" tuning="0.5" tuningIgnoresKeyTrack="true"/>
    </group>
    <group name="Loops" ampEnvEnabled="1">
      <sample path="Samples/tone220.wav" rootNote="57" loNote="40" hiNote="41" loopEnabled="1" loopStart="1000" loopEnd="3999" loopCrossfade="100" loopCrossfadeMode="linear"/>
      <sample path="Samples/tone220.wav" rootNote="57" loNote="42" hiNote="42" loopEnabled="true" loopStart="1000" loopEnd="3999" loopCrossfade="50" loopDuringRelease="false"/>
      <sample path="Samples/looped.wav" rootNote="57" loNote="43" hiNote="43" loopEnabled="true"/>
      <sample path="Samples/tone220.wav" rootNote="57" loNote="44" hiNote="44" loopEnabled="0" loopStart="1000" loopEnd="3999"/>
      <sample path="Samples/tone220.wav" rootNote="57" loNote="45" hiNote="45" ampEnvEnabled="false"/>
    </group>
    <group name="Rules" trigger="release" releaseTriggerDecay="3dB" loCC64="64" hiCC64="127" output1Target="AUX_STEREO_OUTPUT_2">
      <sample path="Samples/tone220.wav" rootNote="57" loNote="30" hiNote="31"/>
      <sample path="Samples/tone220.wav" rootNote="57" loNote="32" hiNote="33" trigger="first" releaseTriggerDecay="0.5"/>
    </group>
    <group name="RR 1" seqMode="round_robin" seqPosition="1" tags="hat" silencedByTags="hat" silencingMode="normal">
      <sample path="Samples/tone220.wav" rootNote="57" loNote="20" hiNote="20"/>
    </group>
    <group name="RR 2" seqMode="round_robin" seqPosition="2" tags="open" silencedByTags="hat" silencingDecay="0.05">
      <sample path="Samples/tone440.wav" rootNote="69" loNote="20" hiNote="20"/>
    </group>
    <group name="Zone RR" seqMode="round_robin" ampVelTrack="0.5">
      <sample path="Samples/tone220.wav" rootNote="57" loNote="22" hiNote="22" seqPosition="1"/>
      <sample path="Samples/tone440.wav" rootNote="69" loNote="22" hiNote="22" seqPosition="2"/>
      <sample path="Samples/tone220.wav" rootNote="57" loNote="22" hiNote="22" seqPosition="3"/>
    </group>
    <group name="True random" seqMode="true_random" seqLength="4">
      <sample path="Samples/tone220.wav" rootNote="57" loNote="24" hiNote="24" seqPosition="1"/>
      <sample path="Samples/tone440.wav" rootNote="69" loNote="24" hiNote="24" seqPosition="3"/>
    </group>
    <group name="Muted" enabled="false" attackCurve="0">
      <sample path="Samples/tone220.wav" rootNote="57" loNote="80" hiNote="80"/>
      <oscillator waveform="sine"/>
    </group>
    <group name="Background" trigger="continuous">
      <sample path="Samples/tone220.wav" rootNote="57" loNote="0" hiNote="127" previousNotes="60" delay="0.5"/>
    </group>
    <group name="Stretch">
      <sample path="Samples/tone220.wav" rootNote="57" loNote="90" hiNote="90" sampleMode="slice_stretch" beats="8" slices="0 1000" playbackMode="memory"/>
      <sample path="Samples/missing.wav" rootNote="57" loNote="91" hiNote="91"/>
      <sample rootNote="57" loNote="92" hiNote="92"/>
    </group>
  </groups>
  <effects><effect type="lowpass" frequency="2000"/></effects>
  <modulators><lfo shape="sine" frequency="2"/></modulators>
  <midi><cc number="1"/></midi>
  <unknownThing/>
</DecentSampler>
'''

LIBRARY_PRESET = '''<?xml version="1.0" encoding="UTF-8"?>
<DecentSampler>
  <groups attack="0" decay="1" sustain="1" release="0.2">
    <group name="Tones">
      <sample path="../Samples/tone220.wav" rootNote="57" loNote="0" hiNote="63"/>
      <sample path="../Samples/stored440.wav" rootNote="69" loNote="64" hiNote="127"/>
      <sample path="../../../outside.wav" rootNote="60" loNote="0" hiNote="0"/>
    </group>
  </groups>
</DecentSampler>
'''

LIBRARY_INFO = '<?xml version="1.0" encoding="UTF-8"?>\n<DecentSamplerLibraryInfo name="Agate Feature Library" productId="agate-test" version="1.0.0"/>\n'

ROOT_PRESET = '''<?xml version="1.0" encoding="UTF-8"?>
<DecentSampler><groups><group><sample path="Samples/tone220.wav" rootNote="57"/></group></groups></DecentSampler>
'''


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'wb') as f:
        f.write(data)


def add(z, name, data, stored=False):
    info = zipfile.ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))
    info.compress_type = zipfile.ZIP_STORED if stored else zipfile.ZIP_DEFLATED
    info.external_attr = 0o644 << 16
    z.writestr(info, data, compresslevel=9 if not stored else None)


def main():
    tone220, tone440 = wav(220), wav(440)
    looped = wav(220, loop=(2205, 4409))

    features = os.path.join(OUT, 'features')
    write(os.path.join(features, 'Features.dspreset'), FEATURES.encode())
    write(os.path.join(features, 'Samples', 'tone220.wav'), tone220)
    write(os.path.join(features, 'Samples', 'tone440.wav'), tone440)
    write(os.path.join(features, 'Samples', 'looped.wav'), looped)

    with zipfile.ZipFile(os.path.join(OUT, 'features.dslibrary'), 'w') as z:
        add(z, 'Agate Feature Library/DSLibraryInfo.xml', LIBRARY_INFO)
        add(z, 'Agate Feature Library/Presets/Tones.dspreset', LIBRARY_PRESET)
        add(z, 'Agate Feature Library/Root.dspreset', ROOT_PRESET)
        add(z, 'Agate Feature Library/Samples/tone220.wav', tone220)
        add(z, 'Agate Feature Library/Samples/stored440.wav', tone440, stored=True)

    for label, bad in (('dotdot', '../evil.dspreset'), ('absolute', '/etc/evil.dspreset')):
        with zipfile.ZipFile(os.path.join(OUT, 'hostile-%s.dslibrary' % label), 'w') as z:
            add(z, 'Lib/Good.dspreset', ROOT_PRESET)
            add(z, bad, ROOT_PRESET)


if __name__ == '__main__':
    main()
