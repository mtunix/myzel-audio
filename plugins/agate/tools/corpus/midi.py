"""Note-on times from a Standard MIDI File (formats 0 and 1), through its tempo map."""

import struct


def _vlq(b, i):
    v = 0
    while True:
        c = b[i]
        i += 1
        v = (v << 7) | (c & 0x7F)
        if not c & 0x80:
            return v, i


def note_ons(path):
    """[(seconds, note, velocity)] for every note-on with a non-zero velocity, in time order."""
    b = open(path, "rb").read()
    if b[:4] != b"MThd":
        raise ValueError(f"{path}: not a MIDI file")
    _, ntrk, div = struct.unpack(">HHH", b[8:14])
    if div & 0x8000:
        raise ValueError(f"{path}: SMPTE time division is not supported")
    i, events = 14, []
    for _ in range(ntrk):
        if b[i:i + 4] != b"MTrk":
            raise ValueError(f"{path}: bad track header")
        end = i + 8 + struct.unpack(">I", b[i + 4:i + 8])[0]
        j, tick, status = i + 8, 0, 0
        while j < end:
            dt, j = _vlq(b, j)
            tick += dt
            c = b[j]
            if c == 0xFF:
                length, k = _vlq(b, j + 2)
                if b[j + 1] == 0x51:
                    events.append((tick, 0, int.from_bytes(b[k:k + 3], "big")))
                j = k + length
                continue
            if c in (0xF0, 0xF7):
                length, k = _vlq(b, j + 1)
                j = k + length
                continue
            if c & 0x80:
                status = c
                j += 1
            kind = status & 0xF0
            n = 1 if kind in (0xC0, 0xD0) else 2
            data = b[j:j + n]
            j += n
            if kind == 0x90 and data[1] > 0:
                events.append((tick, 1, (data[0], data[1])))
        i = end
    # Tempo changes sort before notes on the same tick.
    events.sort(key=lambda e: (e[0], e[1]))
    seconds, last, tempo, out = 0.0, 0, 500000, []
    for tick, kind, data in events:
        seconds += (tick - last) * tempo / 1e6 / div
        last = tick
        if kind == 0:
            tempo = data
        else:
            out.append((seconds, data[0], data[1]))
    return out
