"""What the network hears and what it is. src/dsp/analysis and src/dsp/net do the same in C++; change both or neither."""

import numpy as np
import torch
import torch.nn as nn
import torch.nn.functional as F

BANDS, LOW, HIGH = 64, 60.0, 7600.0
FRAMES_PER_SECOND = 200

_filters = {}


def _filters_for(rate):
    size = 2048 if rate <= 24000 else 4096 if rate <= 50000 else 8192
    mel = lambda hz: 2595 * np.log10(1 + hz / 700)
    edges = 700 * (10 ** (np.linspace(mel(LOW), mel(HIGH), BANDS + 2) / 2595) - 1)
    hz = np.arange(size // 2 + 1) * rate / size
    up = (hz[None] - edges[:-2, None]) / (edges[1:-1] - edges[:-2])[:, None]
    down = (edges[2:, None] - hz[None]) / (edges[2:] - edges[1:-1])[:, None]
    weights = np.maximum(0, np.minimum(up, down))
    return size, weights / weights.sum(1, keepdims=True)


def mel(audio, rate):
    """Mono audio to dB per 5 ms frame and band, through a 25 ms Hann window."""
    if rate not in _filters:
        _filters[rate] = _filters_for(rate)
    size, weights = _filters[rate]
    length = int(round(0.025 * rate))
    length += length % 2
    window = 0.5 - 0.5 * np.cos(2 * np.pi * (np.arange(length) + 0.5) / length)
    window /= window.sum()
    count = int(len(audio) * FRAMES_PER_SECOND // rate) + 1
    padded = np.concatenate([np.zeros(length // 2, "float32"), np.asarray(audio, "float32"), np.zeros(length, "float32")])
    starts = (np.arange(count) * rate / FRAMES_PER_SECOND + 0.5).astype(int)
    out = np.empty((count, BANDS), "float32")
    for a in range(0, count, 2000):
        spectrum = np.fft.rfft(padded[starts[a : a + 2000, None] + np.arange(length)] * window, size)
        out[a : a + 2000] = 10 * np.log10(np.abs(spectrum) ** 2 @ weights.T + 1e-12)
    return out


def prepared(frames):
    """A take against its own loudest and its own colour: 60 dB of range, each band's mean over the sounding frames out."""
    level = 10 * np.log10(np.mean(10 ** (frames / 10), 1) + 1e-12)
    top = np.percentile(level, 99.5)
    frames = np.maximum(frames, top - 60)
    return (frames - frames[level > top - 40].mean(0)) / 12.0


class Block(nn.Module):
    def __init__(self, channels, taps, spacing):
        super().__init__()
        self.dw = nn.Conv1d(channels, channels, taps, padding=spacing * (taps // 2), dilation=spacing, groups=channels)
        self.n = nn.LayerNorm(channels)
        self.a = nn.Linear(channels, 2 * channels)
        self.b = nn.Linear(2 * channels, channels)

    def forward(self, x):
        return x + self.b(F.relu(self.a(self.n(self.dw(x).transpose(1, 2))))).transpose(1, 2)


class Net(nn.Module):
    """Frames in, one vector a frame out. Two takes sing the same thing where the product of their vectors is large."""

    def __init__(self, c=96, out=48, k=9, dil=(1, 2, 4, 8, 1, 2, 4, 8)):
        super().__init__()
        self.cfg = dict(c=c, out=out, k=k, dil=dil)
        self.i = nn.Conv1d(BANDS, c, 5, padding=2)
        self.b = nn.ModuleList(Block(c, k, d) for d in dil)
        self.n = nn.LayerNorm(c)
        self.o = nn.Linear(c, out)

    def forward(self, x):  # batch, time, band
        x = self.i(x.transpose(1, 2))
        for block in self.b:
            x = block(x)
        return self.o(self.n(x.transpose(1, 2)))


def products(a, b, reach):
    """Every frame of a with b's up to `reach` away, and the other way round: batch, time, 2 reach + 1; -1e4 outside."""
    _, time, size = a.shape
    z = torch.bmm(a, b.transpose(1, 2)) * size**-0.5
    z = F.pad(z, (reach, reach, reach, reach), value=-1e4)
    t = torch.arange(time, device=a.device)[:, None] + reach
    other = t + torch.arange(-reach, reach + 1, device=a.device)[None]
    return z[:, t, other], z[:, other, t]
