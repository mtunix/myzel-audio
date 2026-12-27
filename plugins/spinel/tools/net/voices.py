"""Sings a recording again as somebody else, at other times: WORLD resynthesis along a time map that is known exactly."""

import numpy as np
import pyworld
from scipy.ndimage import gaussian_filter1d
from scipy.signal import fftconvolve

HOP_MS = 5.0


def analyse(x, rate):
    x = np.asarray(x, "float64")
    pitch, t = pyworld.dio(x, rate, f0_floor=65, f0_ceil=1050, frame_period=HOP_MS)
    pitch = pyworld.stonemask(x, pitch, t, rate)
    return pitch, pyworld.cheaptrick(x, pitch, t, rate), pyworld.d4c(x, pitch, t, rate)


def wander(rng, count, seconds, amount):
    """A smooth random curve, about `seconds` from one turn to the next, `amount` RMS."""
    s = seconds * 1000 / HOP_MS / 2
    y = gaussian_filter1d(rng.standard_normal(count + int(8 * s)), s)[int(4 * s) : int(4 * s) + count]
    return amount * y / (y.std() + 1e-9)


def held(voice):
    """How much each frame belongs to a held sound, 0 to 1: voiced, and the spectrum standing still."""
    pitch, spectrum, _ = voice
    log = gaussian_filter1d(np.log(spectrum[:, ::8] + 1e-16), 2, axis=0)
    k = 4
    change = np.zeros(len(pitch))
    change[k:-k] = np.sqrt(np.mean((log[2 * k :] - log[: -2 * k]) ** 2, 1))
    voiced = gaussian_filter1d((pitch > 0).astype(float), 2)
    return gaussian_filter1d(np.clip((1.75 - gaussian_filter1d(change, 2)) / 0.75, 0, 1) * voiced, 3)


def lateness(rng, still, most=0.24):
    """Seconds the copy is late at every frame. Most of it changes in held sounds: singers differ in how long they
    hold, less in how fast they speak a consonant."""
    n = len(still)
    late = wander(rng, n, rng.uniform(0.18, 0.5), rng.uniform(0.02, 0.07)) + wander(rng, n, 1.5, rng.uniform(0, 0.05))
    late = np.clip(late + rng.normal(0, 0.02), -most, most)
    speed = np.gradient(late, HOP_MS / 1000)
    late = late / max(1, np.percentile(np.abs(speed), 99.7) / 0.45)
    speed = np.gradient(late, HOP_MS / 1000) * (0.35 + 1.5 * still)
    gain = np.ptp(late) / (np.ptp(np.cumsum(speed) * HOP_MS / 1000) + 1e-6)
    speed = np.clip(speed * np.clip(gain, 0.5, 2.5) - speed.mean(), -0.45, 0.8)
    out = late[0] + np.concatenate([[0], np.cumsum(speed[:-1]) * HOP_MS / 1000])
    return out - np.clip(out.mean(), -9, 9) * 0.5


def sing_again(voice, rate, rng, sung, late, still):
    pitch, spectrum, breath = voice
    n = len(pitch)
    m = np.arange(n)
    source = np.interp(m, m + late * 1000 / HOP_MS, m)  # the original's frame that each of the copy's sings
    i0 = np.clip(np.floor(source).astype(int), 0, n - 1)
    i1 = np.minimum(i0 + 1, n - 1)
    w = (source - i0)[:, None]
    log = np.log(spectrum + 1e-16)

    # What is accidental in a held sound goes, and this voice brings its own. Without it the network learns to match
    # wobbles that two real takes never share.
    h = still[:, None]
    log = log * (1 - h) + gaussian_filter1d(log, rng.uniform(12, 30), axis=0, truncate=2.5) * h
    voiced = pitch > 0
    if voiced.any():
        semitones = np.interp(m, m[voiced], 12 * np.log2(pitch[voiced]))
        semitones = semitones * (1 - still) + gaussian_filter1d(semitones, rng.uniform(14, 26)) * still
        pitch = np.where(voiced, 2 ** (semitones / 12), 0)
    for _ in range(5):
        ripple, every, amount = rng.uniform(1, 9), rng.uniform(0.06, 0.4), rng.uniform(0.03, 0.22)
        shape = np.cos(np.pi * ripple * np.linspace(0, 1, log.shape[1]) + rng.uniform(0, 6))
        log = log + wander(rng, n, every, amount)[:, None] * shape[None]
    log = log[i0] * (1 - w) + log[i1] * w
    a = breath[i0] * (1 - w) + breath[i1] * w
    pitch = pitch[np.clip(np.round(source).astype(int), 0, n - 1)].copy()

    # Another mouth: formants moved as a whole and a little more here and there, colour and effort drifting.
    bins = log.shape[1]
    q = np.arange(bins) / (bins - 1)
    warp = rng.uniform(0.83, 1.2) * np.exp(wander(rng, n, 0.4, rng.uniform(0, 0.035)))
    bend = wander(rng, n, 0.5, rng.uniform(0, 0.03))
    at = np.clip(q[None] / (warp[:, None] * (1 + bend[:, None] * np.cos(np.pi * q[None] * 3))), 0, 1) * (bins - 1)
    below = np.minimum(at.astype(int), bins - 2)
    part = at - below
    row = m[:, None]
    log = log[row, below] * (1 - part) + log[row, below + 1] * part
    a = a[row, below] * (1 - part) + a[row, below + 1] * part
    tilt = wander(rng, n, 0.8, rng.uniform(0, 0.8)) + rng.normal(0, 0.8)
    log = log + tilt[:, None] * (0.5 - np.sqrt(q))[None] * 2
    for centre in rng.uniform(0.03, 0.6, 4):
        log = log + wander(rng, n, 0.35, rng.uniform(0, 0.45))[:, None] * np.exp(-0.5 * ((q - centre) / 0.05) ** 2)[None]
    if rng.random() < 0.5:
        log = gaussian_filter1d(log, rng.uniform(0.5, 3), axis=0)  # lazier consonants
    log = log + wander(rng, n, 0.6, rng.uniform(0, 0.5))[:, None]
    a = np.clip(a ** rng.uniform(0.5, 1.2) + rng.uniform(0, 0.12) * (rng.random() < 0.5), 1e-3, 1)

    # Another melody: a harmony, an octave, its own vibrato, now and then a whisper.
    voiced = pitch > 0
    if voiced.any():
        semitones = 12 * np.log2(np.where(voiced, pitch, 1))
        middle = np.median(semitones[voiced])
        move = rng.choice([0, 0, 0, -12, 12, 3, 4, -3, 5, 7, -5, -4]) if sung else rng.uniform(-8, 8)
        semitones = middle + (semitones - middle) * (1 if sung else rng.uniform(0.3, 1.6)) + move
        semitones = semitones + wander(rng, n, 0.5, rng.uniform(0.05, 0.35))
        if rng.random() < 0.5:
            depth = rng.uniform(0.1, 0.9) * np.clip(wander(rng, n, 0.8, 1), 0, 1)
            semitones += depth * np.sin(2 * np.pi * rng.uniform(4.5, 6.8) * m * HOP_MS / 1000 + rng.uniform(0, 6))
        pitch = np.where(voiced, np.clip(2 ** (semitones / 12), 55, 1400), 0)
        if rng.random() < 0.08:
            pitch[:] = 0
    return pyworld.synthesize(pitch, np.exp(log).astype("float64", order="C"), a.astype("float64", order="C"), rate, HOP_MS)


def record(y, rate, rng):
    """Another microphone, a little room, a little noise."""
    n = len(y)
    spectrum = np.fft.rfft(y)
    colour = np.interp(np.sqrt(np.linspace(0, 1, len(spectrum))), np.linspace(0, 1, 8), rng.normal(0, 3.5, 8))
    y = np.fft.irfft(spectrum * 10 ** (colour / 20), n)
    if rng.random() < 0.4:
        length = int(rng.uniform(0.05, 0.35) * rate)
        room = rng.standard_normal(length) * np.exp(-6.9 * np.arange(length) / length)
        room *= rng.uniform(0.05, 0.35) / np.sqrt((room**2).sum())
        room[0] = 1
        y = fftconvolve(y, room)[:n]
    y = y + rng.standard_normal(n) * np.sqrt(np.mean(y**2)) * 10 ** (rng.uniform(-65, -28) / 20)
    return y / (np.abs(y).max() + 1e-9) * rng.uniform(0.2, 0.9)
