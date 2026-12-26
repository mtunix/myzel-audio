"""export.py <model.pt> <spinel.net>: the trained network as src/dsp/net/Net.cpp reads it. Dense weights take 8 bits, a
scale for every row; the rest are floats."""

import struct
import sys

import numpy as np
import torch

model = torch.load(sys.argv[1], map_location="cpu")
weights = {name: v.float().numpy() for name, v in model["w"].items()}
config = model["cfg"]
out = []


def number(v):
    out.append(struct.pack("<I", int(v)))


def floats(a):
    out.append(np.asarray(a, "<f4").tobytes())


def rows(a):
    scale = np.maximum(np.abs(a).max(1), 1e-9) / 127
    floats(scale)
    out.append(np.round(a / scale[:, None]).astype("int8").tobytes())


def dense(name):
    rows(weights[name + ".weight"])
    floats(weights[name + ".bias"])


first = weights["i.weight"]  # output, band, tap
out.append(b"SPN1")
for v in (64, config["c"], config["out"], config["k"], len(config["dil"]), first.shape[2]):
    number(v)
rows(first.transpose(0, 2, 1).reshape(first.shape[0], -1))
floats(weights["i.bias"])
for n, spacing in enumerate(config["dil"]):
    block = f"b.{n}."
    number(spacing)
    floats(weights[block + "dw.weight"][:, 0].T)
    floats(weights[block + "dw.bias"])
    floats(weights[block + "n.weight"])
    floats(weights[block + "n.bias"])
    dense(block + "a")
    dense(block + "b")
floats(weights["n.weight"])
floats(weights["n.bias"])
dense("o")
with open(sys.argv[2], "wb") as f:
    f.write(b"".join(out))
print(sum(map(len, out)) // 1024, "KB")
