#!/usr/bin/env python3
"""Compare rendered frames with the reference look.  usage: look.py [--crops DIR]  (run in the repo root)

Renders the reference moments with build/src/boardmarkedd and compares them with $GOLDEN
(default /var/tmp/anim-wallpaper/golden). Exits 1 when a frame leaves the limits.
"""
import fcntl, os, subprocess, sys, tempfile
import numpy as np
from PIL import Image

# 18954.18: a hill reaches the near edge of the mesh. 22323.90, 94770.89: edge-on triangles that once gave NaN.
TIMES = "0 10 25 60 300 485 840 5000 18954.18 22323.90 36000 94770.89".split()
MEAN, FAR = 0.30, 0.10       # mean abs difference in 8-bit levels; % of pixels more than 12 levels off
gold = os.environ.get("GOLDEN", "/var/tmp/anim-wallpaper/golden")
crops = sys.argv[sys.argv.index("--crops") + 1] if "--crops" in sys.argv else None
bad = False
lock = open("/var/tmp/anim-wallpaper/gpu.lock", "w")
fcntl.flock(lock, fcntl.LOCK_EX)      # do not disturb a measurement of another worktree
with tempfile.TemporaryDirectory(dir="/var/tmp") as d:
    subprocess.run(["build/src/boardmarkedd", "render", "terrain", f"{d}/f", *TIMES], check=True)
    for t in TIMES:
        a = np.asarray(Image.open(f"{gold}/f-{t}.png").convert("RGB")).astype(np.int16)
        b = np.asarray(Image.open(f"{d}/f-{t}.ppm")).astype(np.int16)
        diff = np.abs(a - b).max(-1)
        mean, far = diff.mean(), 100 * (diff > 12).mean()
        ok = mean <= MEAN and far <= FAR
        bad |= not ok
        print(f"t={t:>6}  mean {mean:.3f}  >12 levels {far:.4f}%  max {diff.max():3d}  {'ok' if ok else 'FAIL'}")
        if crops:
            os.makedirs(crops, exist_ok=True)
            # the 480x270 window that differs most, 3x: reference above, candidate below
            s = diff[:1440 // 90 * 90, :3440 // 80 * 80].reshape(16, 90, 43, 80).sum((1, 3))
            w = np.array([[s[y:y+3, x:x+6].sum() for x in range(38)] for y in range(14)])
            y, x = np.unravel_index(w.argmax(), w.shape)
            out = Image.new("RGB", (1440, 1630))
            for i, im in enumerate((a, b)):
                c = im[y*90:y*90+270, x*80:x*80+480].astype(np.uint8)
                out.paste(Image.fromarray(c).resize((1440, 810), 0), (0, 820 * i))
            out.save(f"{crops}/worst-{t}.png")
sys.exit(bad)
