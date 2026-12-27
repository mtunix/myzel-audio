"""train.py <clips> <model.pt> [--minutes M] [--channels C]

Where in the other take is this frame? Cross entropy over half a second either way, asked from both sides. Needs a CUDA
card; writes the running average of the weights every minute."""

import argparse
import glob
import math
import time

import numpy as np
import torch
import torch.nn.functional as F

from model import Net, products

REACH, LENGTH, BATCH = 100, 720, 24  # frames, frames, clips
SILENCE = -4.0

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("clips")
parser.add_argument("model")
parser.add_argument("--minutes", type=float, default=20)
parser.add_argument("--channels", type=int, default=96)
options = parser.parse_args()
torch.manual_seed(0)
rng = np.random.default_rng(0)
dev = "cuda"

clips = []
for f in sorted(glob.glob(options.clips + "/*.npz")):
    with np.load(f) as z:
        clips.append((z["frames"], z["late"]))
held, clips = clips[::25], [c for i, c in enumerate(clips) if i % 25]
print(len(clips), "clips to train on,", len(held), "to check with", flush=True)


def crop(clip, rng):
    """Two of a clip's three takes over the same stretch, and for every frame of the first how much later the second is."""
    frames, late = clip
    a, b = rng.permutation(3)[:2]
    n = len(late[0])
    m = np.arange(n)
    start = int(rng.integers(0, max(1, n - LENGTH)))
    here = np.arange(start, start + LENGTH)
    original = np.interp(here, m + late[a] * 200, m)
    shift = original + np.interp(original, m, late[b]) * 200 - here
    inside = here < n - 1
    cut = lambda x: np.where((here < n)[:, None], x[np.minimum(here, n - 1)], SILENCE).astype("float32")
    return cut(frames[a]), cut(frames[b]), shift.astype("float32"), inside.astype("float32")


def batch(clips, rng):
    chosen = [crop(clips[i], rng) for i in rng.integers(0, len(clips), BATCH)]
    return [torch.from_numpy(np.stack(v)).to(dev, non_blocking=True) for v in zip(*chosen)]


def pauses(a, b, shift):
    """Pauses cut into both takes at the same moment of the song: a phrase starts together, but may have ended earlier in
    one of them. Also weights: a start counts more, and what one take no longer sings is not asked for."""
    count, time_, _ = a.shape
    k = torch.arange(time_, device=dev)[None].float()
    quiet_a, quiet_b = a.amin(1, keepdim=True), b.amin(1, keepdim=True)
    weight = torch.ones(count, time_, device=dev)
    for _ in range(3):
        on = torch.rand(count, 1, device=dev) < 0.45
        end = torch.randint(30, time_ - 5, (count, 1), device=dev)
        start = (end - 10 - 110 * torch.rand(count, 1, device=dev) ** 2).clamp(min=0)
        end_b = end + shift.gather(1, end)
        start_b = (start + shift.gather(1, start.long()) + (torch.rand(count, 1, device=dev) * 2 - 1) * 25).minimum(end_b - 6)
        cut_a, cut_b = on & (k >= start) & (k < end), on & (k >= start_b) & (k < end_b)
        a = torch.where(cut_a[..., None], quiet_a, a)
        b = torch.where(cut_b[..., None], quiet_b, b)
        partner = k + shift
        weight = weight * ~(on & (partner >= start_b) & (partner < end_b) & ~cut_a)
        weight = torch.where(on & (k >= end) & (k < end + 12), weight * 3, weight)
    return a, b, weight


def disturbed(x):
    """Another colour, a noise floor, two gaps in the spectrum."""
    count, time_, bands = x.shape
    x = x + F.interpolate(torch.randn(count, 1, 7, device=dev) * 0.25, bands, mode="linear")
    floor = torch.rand(count, 1, 1, device=dev) * 2.6 - 5.2 + torch.randn(count, time_, bands, device=dev) * 0.12
    x = torch.logaddexp(x * 2.76, floor * 2.76) / 2.76  # 12 dB is 2.76 nepers of power
    k = torch.arange(bands, device=dev)[None]
    for _ in range(2):
        low = torch.randint(0, bands - 8, (count, 1), device=dev)
        width = torch.randint(0, 8, (count, 1), device=dev)
        x = x.masked_fill(((k >= low) & (k < low + width))[:, None], -1.0)
    return x


def loudness(a, inside):
    return inside * (0.03 + torch.sigmoid((a.mean(-1) + 2.2) * 3))


def loss_of(z, shift, weight):
    offsets = torch.arange(-REACH, REACH + 1, device=dev)[None, None]
    target = torch.exp(-0.5 * ((offsets - shift[..., None]) / 1.3) ** 2) * (z > -9e3)
    target = target / (target.sum(-1, keepdim=True) + 1e-6)
    weight = weight * (shift.abs() < REACH - 3)
    return -(target * F.log_softmax(z.float(), -1).clamp(min=-60)).sum(-1), weight


def seen_from_b(shift, weight):
    time_ = shift.shape[1]
    partner = (torch.arange(time_, device=dev)[None] + shift).round().long()
    inside = (partner >= 0) & (partner < time_)
    partner = partner.clamp(0, time_ - 1)
    return torch.zeros_like(shift).scatter_(1, partner, -shift), torch.zeros_like(weight).scatter_(1, partner, weight * inside)


net = Net(c=options.channels).to(dev)
print(sum(p.numel() for p in net.parameters()), "weights")
optimizer = torch.optim.AdamW(net.parameters(), 2e-3, weight_decay=0.02, betas=(0.9, 0.98))
average = {k: v.clone() for k, v in net.state_dict().items()}
scaler = torch.amp.GradScaler()


@torch.inference_mode()
def check():
    judged = Net(**net.cfg).to(dev).eval()
    judged.load_state_dict(average)
    same = np.random.default_rng(9)
    sums = np.zeros(4)
    for _ in range(8):
        a, b, shift, inside = batch(held, same)
        z = products(judged(a), judged(b), REACH)[0]
        loss, w = loss_of(z, shift, loudness(a, inside))
        off = (z.argmax(-1) - REACH - shift).abs()
        sums += [(v * w).sum().item() for v in (loss, off <= 2, off <= 4, torch.ones_like(w))]
    print(f"  loss {sums[0] / sums[3]:.3f}, single frames within 10 ms {100 * sums[1] / sums[3]:.1f} %, 20 ms {100 * sums[2] / sums[3]:.1f} %", flush=True)


began, step, minute = time.time(), 0, 0
while (done := (time.time() - began) / 60 / options.minutes) < 1:
    for group in optimizer.param_groups:
        group["lr"] = 2e-3 * min(1, step / 300) * (0.5 + 0.5 * math.cos(math.pi * done)) + 1e-5
    a, b, shift, inside = batch(clips, rng)
    a, b, asked = pauses(a, b, shift)
    weight = loudness(a, inside) * asked
    with torch.autocast("cuda", dtype=torch.float16):
        va, vb = net(disturbed(a)), net(disturbed(b))
    za, zb = products(va.float(), vb.float(), REACH)
    loss = 0
    for z, (s, w) in ((za, (shift, weight)), (zb, seen_from_b(shift, weight))):
        each, w = loss_of(z, s, w)
        loss = loss + (each * w).sum() / w.sum()
    optimizer.zero_grad()
    scaler.scale(loss).backward()
    scaler.unscale_(optimizer)
    torch.nn.utils.clip_grad_norm_(net.parameters(), 1.0)
    scaler.step(optimizer)
    scaler.update()
    step += 1
    keep = min(0.998, step / (step + 20))
    for k, v in net.state_dict().items():
        average[k].lerp_(v, 1 - keep) if v.is_floating_point() else average[k].copy_(v)
    if (now := int((time.time() - began) / 60)) > minute:
        minute = now
        print(f"{minute} min, step {step}, loss {loss.item() / 2:.3f}", flush=True)
        check()
        torch.save(dict(w=average, cfg=net.cfg), options.model)
torch.save(dict(w=average, cfg=net.cfg), options.model)
