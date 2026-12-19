#!/usr/bin/env python3
"""Writes multisample/features.multisample, the generated feature file for Bitwig's .multisample.

Every attribute and element of the format's XSD (the Bitwig repository's README), each value Agate
maps differently (a fractional position, a transposition, a velocity of 0, round robin), every item
the load report must list once (select, an unknown attribute, an unknown element, the README's
round-robin attribute, a missing file), on short synthetic tones: 0.25 s, 16-bit, 44.1 kHz. The
test's expectations are written by hand from this file (src/formats/NOTES.md, Test material).
Deterministic: a fixed zip date, stored entries in a fixed order. CC0, like the file it writes.

    python3 -I generate_multisample.py
"""

import io
import math
import os
import struct
import sys
import wave
import zipfile

RATE = 44100
FRAMES = RATE // 4


def tone(frequency, channels=1):
    out = io.BytesIO()
    with wave.open(out, "wb") as w:
        w.setnchannels(channels)
        w.setsampwidth(2)
        w.setframerate(RATE)
        frames = bytearray()
        for i in range(FRAMES):
            fade = min(1.0, i / 64.0, (FRAMES - 1 - i) / 64.0)
            v = int(round(0.5 * fade * 32767.0 * math.sin(2.0 * math.pi * frequency * i / RATE)))
            for c in range(channels):
                frames += struct.pack("<h", v if c == 0 else -v)
        w.writeframes(bytes(frames))
    return out.getvalue()


XML = """<?xml version="1.0" encoding="UTF-8"?>
<multisample name="Agate Features">
   <generator>Agate test generator</generator>
   <category>Test</category>
   <creator>Myzel Audio</creator>
   <description>Every attribute of the format, once.</description>
   <keywords>
      <keyword>generated</keyword>
      <keyword>test</keyword>
   </keywords>
   <group name="Sustain" color="d92e24"/>
   <group name="Robin"/>
   <sample file="A3.wav" gain="-3.5" group="0" parameter-1="0.25" parameter-2="-0.5" parameter-3="1" reverse="false" sample-start="100.4" sample-stop="11000" zone-logic="always-play">
      <key root="57" track="0.5" tune="0.37" low="48" high="59" low-fade="3" high-fade="2"/>
      <velocity low="0" high="100" low-fade="10" high-fade="5"/>
      <select/>
      <loop mode="loop" start="4000.6" stop="9000" fade="0.25"/>
   </sample>
   <sample file="C4.wav" gain="1.25" group="0" reverse="true" zone-logic="always-play" foo="bar">
      <key root="60" tune="2.5" low="60" high="71"/>
      <velocity low="1" high="127"/>
      <select low="1" high="64" high-fade="4"/>
      <loop mode="ping-pong" start="2000" stop="10000" fade="0.1"/>
      <bar/>
   </sample>
   <sample file="Stereo.wav" group="1" zone-logic="round-robin" round-robin="1">
      <key root="72" low="72" high="83"/>
      <velocity/>
      <select/>
      <loop mode="off" start="0" stop="11025"/>
   </sample>
   <sample file="A3.wav" group="1" zone-logic="round-robin">
      <key root="72" low="72" high="83"/>
      <velocity/>
      <select/>
   </sample>
   <sample file="C4.wav" group="1" zone-logic="round-robin">
      <key root="72" low="72" high="83"/>
      <velocity/>
      <select/>
   </sample>
   <sample file="Stereo.wav" zone-logic="always-play">
      <key root="84" low="84" high="95"/>
      <velocity/>
      <select/>
      <loop mode="loop" start="6000" fade="0.5"/>
   </sample>
   <sample file="A3.wav" group="0" sample-start="1000">
      <key root="45" low="40" high="47"/>
      <velocity/>
      <select/>
      <loop mode="loop" start="1500" stop="9000" fade="0.5"/>
   </sample>
   <sample file="Missing.wav" group="0">
      <key root="96" low="96" high="127"/>
      <velocity/>
      <select/>
   </sample>
</multisample>
"""


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    target = os.path.join(here, "multisample", "features.multisample")
    entries = [
        ("multisample.xml", XML.encode("utf-8")),
        ("A3.wav", tone(220.0)),
        ("C4.wav", tone(261.6255653)),
        ("Stereo.wav", tone(523.2511306, channels=2)),
    ]
    with zipfile.ZipFile(target, "w", zipfile.ZIP_STORED) as z:
        for name, data in entries:
            info = zipfile.ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_STORED
            info.external_attr = 0o644 << 16
            z.writestr(info, data)
    print(target, os.path.getsize(target), "bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
