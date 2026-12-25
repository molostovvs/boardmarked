"""Bake the heightfield of gen-terrain-lines.py as 4 separately movable layers, their mip levels 4 and 5, + the light-spot mask."""
import sys
import numpy as np
from scipy import ndimage as ndi
seed, out = int(sys.argv[1]), sys.argv[2]
rng = np.random.default_rng(seed)
N, STEP = 3072, 3
def octave(sigma, amp):
    n = ndi.gaussian_filter(rng.standard_normal((N, N)).astype(np.float32), sigma, mode="wrap")
    return amp * n / n.std()
o110, o55, o26, o12, _ = octave(110, 1.0), octave(55, .6), octave(26, .32), octave(12, .05), octave(6, 0.)
n = octave(45, 1.0)
ridge = np.clip(1 - np.sqrt(n**2 + .35) / 2, 0, None) ** 3 * 2.6
L = [ndi.gaussian_filter(a.astype(np.float32), 5, mode="wrap") * 1.4 for a in (o110*1.9, o55*1.9, (o26+o12)*1.9, ridge)]
h = sum(L); p = np.percentile(h, 30); L[0] -= p; h -= p
print("h range", h.min(), h.max(), "layers", [(float(a.min()), float(a.max())) for a in L])
s = rng.random((2160 // 64 + 2, 5160 // 64 + 2)).astype(np.float32)
s = ndi.gaussian_filter(s, 1.5)
s = np.clip((s - s.mean()) / s.std() * .5 + .5, 0, 1)
tex = np.stack([ndi.uniform_filter(a, STEP, mode="wrap")[1::STEP, 1::STEP] for a in L], -1).astype(np.float16)
mips = [tex.astype(np.float32).reshape(n, 1024 // n, n, 1024 // n, 4).mean((1, 3)).astype(np.float16) for n in (64, 32)]
print(tex.shape, s.shape)
with open(out, "wb") as f:
    for t in (tex, *mips): f.write(t.tobytes())
    f.write((s * 255).astype(np.uint8).tobytes())
