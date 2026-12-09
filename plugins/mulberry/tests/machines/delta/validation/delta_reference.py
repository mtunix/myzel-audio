#!/usr/bin/env python3
"""Independent reference for Delta's machine core: an adaptive delta modulator (CVSD and Jayant
step generators blended by ADAPT) around a bit memory, with Holters & Parker's clocked sampling of
the pre-filter and the decoder's staircase through the output filter.

Built as the hardware runs, not as the C++ does: the encoder writes bits into a bit memory, and a
second codec, the decoder, reads them D clocks later and rebuilds the staircase at read time. The
C++ decodes at write time and keeps the output filter's modes per bit; the two agree exactly at a
steady clock because the codec's rule is per bit (plugins/mulberry PLAN.md, Delta). Everything
else is constructed independently: the Butterworth poles and residues from numpy's polynomial
roots, each clock instant from its index (t_k = k / f_clock), the pre-filter's value at t_k by
integrating its modes exactly from the host samples, the output modes stepped through every held
value between host instants.

    MULBERRY_DUMP_DIR=/tmp/mb build/plugins/mulberry/tests/MulberryTests_delta "*Python*"
    python3 delta_reference.py /tmp/mb             # compares delta_output.f64 (gate -100 dB)
    python3 delta_reference.py --selftest          # decode at write == decode at read, any clock

The case (fixed here and in the C++ test): 48 kHz, clock 250 kHz, D = 2000 bits, ADAPT 0.3,
Noise 0, the front end on, filters 18 kHz; the input is `test_input()`.
"""
import math
import sys

import numpy as np

FS, CLOCK, DELAY, ADAPT, CUTOFF, LENGTH = 48000.0, 250000.0, 2000, 0.3, 18000.0, 7200

# The codec (SPEC: constants per bit, the same for every memory and clock).
P, Q = 1.5, 0.66                    # Jayant's one-bit-memory multipliers
SYLLABIC_BITS = 2048.0              # CVSD syllabic filter time constant
LEAK_BITS = 8000.0                  # principal integrator leak
STEP_MAX = 1.0 / 16.0               # largest step, record level per bit
RAIL = 2.0                          # integrator rails
RESOLUTION = (1.0 - math.exp(-1.0 / SYLLABIC_BITS)) * STEP_MAX   # comparator, step registers, Jayant's start
REST_CLEAR = 1.0e-6                 # with no step at all, the integrator clears below this
FRONT_END = 2.0                     # op-amp rails


def butterworth_modes(cutoff, order=4):
    wc = 2 * np.pi * cutoff
    poles = np.roots(np.poly(wc * np.exp(1j * np.pi * (2 * np.arange(order) + 1 + order) / (2 * order))))
    poles = poles[poles.imag > 0]
    full = np.concatenate([poles, np.conj(poles)])
    den = np.poly(full)
    gain = np.real(np.prod(-full))
    residues = np.array([gain / np.polyval(np.polyder(den), p) for p in poles])
    return poles, residues


class Codec:
    """One codec: the encoder runs it after its comparator, the decoder on the received bits."""

    def __init__(self, adapt):
        self.a = adapt
        self.beta_s = math.exp(-1.0 / SYLLABIC_BITS)
        self.charge = (1.0 - self.beta_s) * STEP_MAX
        self.leak = math.exp(-1.0 / LEAK_BITS)
        self.y = 0.0
        self.vc = 0.0
        self.vj = 0.0
        self.history = [1, -1]          # the last two bits, newest first: an idle start

    def comparator(self, x):
        e = x - self.y
        if e > RESOLUTION:
            return 1
        if e < -RESOLUTION:
            return -1
        return -self.history[0]         # a tie continues the idle pattern: never a run

    def step(self, bit):
        same = bit == self.history[0]
        run = same and self.history[0] == self.history[1]
        self.vc = self.beta_s * self.vc + (self.charge if run else 0.0)
        if self.vc < RESOLUTION:
            self.vc = 0.0
        if same:
            self.vj = min(max(P * self.vj, RESOLUTION), STEP_MAX)
        else:
            self.vj = Q * self.vj
            if self.vj < RESOLUTION:
                self.vj = 0.0
        size = (1.0 - self.a) * self.vc + self.a * self.vj
        y = self.leak * self.y + bit * size
        if size == 0.0 and abs(y) < REST_CLEAR:
            y = 0.0
        self.y = min(max(y, -RAIL), RAIL)
        self.history = [bit, self.history[0]]
        return self.y


def front_end(u, a=FRONT_END):
    """The op-amp: x + residual, the Pade clip's residual a clip(x/a) - x by its antiderivative."""
    def clip(x):
        v = min(max(x / a, -3.0), 3.0)
        return a * v * (27.0 + v * v) / (27.0 + 9.0 * v * v)

    def integral(x):
        v = abs(x / a)
        if v <= 3.0:
            return a * a * (v * v / 18.0 + 4.0 / 3.0 * math.log1p(v * v / 3.0)) - 0.5 * x * x
        return a * a * (0.5 + 4.0 / 3.0 * math.log(4.0) + v - 3.0) - 0.5 * x * x

    out = np.zeros(len(u))
    xp, ip = 0.0, 0.0
    for n, x in enumerate(u):
        if abs(x - xp) > 1e-5:
            i = integral(x)
            r = (i - ip) / (x - xp)
            ip = i
        else:
            m = 0.5 * (x + xp)
            r = clip(m) - m
            ip = integral(x)
        xp = x
        out[n] = min(max(x + r, -a), a)
    return out


def test_input(n=LENGTH):
    """Bucket's test signal, five times louder (overload, rails) in the middle, then silence."""
    u = np.zeros(n)
    state = 77
    for i in range(n):
        state ^= (state << 13) & 0xFFFFFFFF
        state ^= state >> 17
        state ^= (state << 5) & 0xFFFFFFFF
        noise = state / 4294967296.0 - 0.5
        g = 1.0 if i < n // 3 else (5.0 if i < n // 2 else 0.0)
        u[i] = g * (0.5 * math.sin(2 * math.pi * 997.0 * i / FS) + 0.3 * noise)
    return u


def clock_instants(clocks, fs):
    """Clock instants for a clock rate per host period: t_k from the clock's index. A steady clock
    gives t_k = k / f; a changing one integrates the rate period by period."""
    T = 1.0 / fs
    out = []
    k = 1
    edge = 0.0                      # clock periods elapsed at the start of each host period
    for m, f in enumerate(clocks):
        nxt = edge + f * T
        while k <= nxt + 1e-12:
            out.append(m * T + (k - edge) / f)
            k += 1
        edge = nxt
    return np.array(out)


def run(u, fs=FS, clock=CLOCK, delay=DELAY, adapt=ADAPT, cutoff=CUTOFF, with_front_end=True,
        clocks=None, decode_at_write=False):
    """The machine core: returns the output at the host instants (and the bits)."""
    T = 1.0 / fs
    n = len(u)
    clocks = np.full(n, clock) if clocks is None else np.asarray(clocks, dtype=float)
    p, r = butterworth_modes(cutoff)
    v = front_end(u) if with_front_end else np.asarray(u, dtype=float)
    tk = clock_instants(clocks, fs)
    tk = tk[tk <= n * T + 1e-15]

    # Encoder: the pre-filter's exact output at each instant, from the host impulses strictly before.
    encoder = Codec(adapt)
    bits = np.zeros(len(tk), dtype=np.int8)
    written = np.zeros(len(tk))
    state = np.zeros(len(p), dtype=complex)
    host, t_last = 0, 0.0
    for i, t in enumerate(tk):
        while (host + 1) * T < t - 1e-15 and host < n:
            state = state * np.exp(p * ((host + 1) * T - t_last)) + v[host] * T
            t_last = (host + 1) * T
            host += 1
        x = float(np.real(np.sum(2.0 * r * state * np.exp(p * (t - t_last)))))
        bits[i] = encoder.comparator(x)
        written[i] = encoder.step(int(bits[i]))

    # Decoder: the bit memory read `delay` clocks later, rebuilt by its own codec at read time.
    if decode_at_write:
        held = np.concatenate([np.zeros(delay), written])[:len(tk)]
    else:
        decoder = Codec(adapt)
        held = np.zeros(len(tk))
        for i in range(delay, len(tk)):
            held[i] = decoder.step(int(bits[i - delay]))

    # Output filter: the staircase steps at the read instants; read at the host instants.
    out = np.zeros(n)
    g = -r / p
    y = np.zeros(len(p), dtype=complex)
    value, t_now, j = 0.0, 0.0, 0
    for m in range(n):
        t_host = (m + 1) * T
        while j < len(tk) and tk[j] <= t_host + 1e-15:
            y = g * value + (y - g * value) * np.exp(p * (tk[j] - t_now))
            t_now = tk[j]
            value = held[j]
            j += 1
        y = g * value + (y - g * value) * np.exp(p * (t_host - t_now))
        t_now = t_host
        out[m] = float(np.real(np.sum(2.0 * y)))
    return out, bits, held


def selftest():
    """Decoding at write time and at read time give the same staircase and output, with a steady
    clock and through a clock glide (the rule is per bit)."""
    u = test_input()
    ok = True
    glide = 250000.0 * np.exp(np.log(0.5) * np.clip((np.arange(LENGTH) - 2000) / 2400.0, 0.0, 1.0))
    for name, clocks in (("steady", None), ("glide 250 -> 125 kHz", glide)):
        a, _, ha = run(u, clocks=clocks)
        b, _, hb = run(u, clocks=clocks, decode_at_write=True)
        same = np.array_equal(ha, hb) and np.array_equal(a, b)
        print(f"{name}: decode at read == decode at write: {same} "
              f"(max staircase difference {np.max(np.abs(ha - hb)):.3g})")
        ok &= same
    return ok


def main():
    if len(sys.argv) > 1 and sys.argv[1] == "--selftest":
        sys.exit(0 if selftest() else 1)
    u = np.fromfile(sys.argv[1] + "/delta_input.f64")
    y_cpp = np.fromfile(sys.argv[1] + "/delta_output.f64")
    y, bits, _ = run(u)
    m = min(len(y), len(y_cpp))
    err = y[:m] - y_cpp[:m]
    db = 10 * np.log10((np.sum(err ** 2) + 1e-300) / (np.sum(y_cpp[:m] ** 2) + 1e-300))
    print(f"error energy {db:.1f} dB relative to the signal (gate -100 dB)")
    try:
        bits_cpp = np.fromfile(sys.argv[1] + "/delta_bits.i8", dtype=np.int8)
        k = min(len(bits), len(bits_cpp))
        print(f"bits: {int(np.sum(bits[:k] != bits_cpp[:k]))} of {k} differ")
    except FileNotFoundError:
        pass
    sys.exit(0 if db < -100 else 1)


if __name__ == "__main__":
    main()
