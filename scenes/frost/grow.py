#!/usr/bin/env python3
import pathlib
import numpy as np
from PIL import Image

CELLS_PER_UNIT = 500
WIDTH, HEIGHT = 2 * CELLS_PER_UNIT, 2 * CELLS_PER_UNIT
MARGIN = 20
STEPS = 1000
STEM, LIMB, FEATHER, BARB = range(4)
SPEED = np.array([1.0, 0.72, 0.5, 0.3])
LOOK_AHEAD = np.array([7.0, 6.0, 4.0, 1.9])
SPACING = np.array([10.0, 10.0, 3.9, 1e9])
SIDE_ANGLE = np.radians([52.0, 52.0, 50.0, 0.0])
PIECE = 32.0
LIMB_SHARE = 0.042
PANEL_SEEDS = (8, 3)
TEXELS_PER_ROW = 768
TEXELS_PER_BRANCH = 3
LARGEST_CURVATURE = 0.02
LONGEST = 160.0


def smooth_noise(rng, points, spacing):
    knots = rng.uniform(-1, 1, int(points / spacing) + 3)
    at = np.arange(points) / spacing
    k, f = at.astype(int), at % 1
    f = f * f * (3 - 2 * f)
    return knots[k] * (1 - f) + knots[k + 1] * f


def reach_of_frost(rng):
    side = 1 + 0.22 * smooth_noise(rng, HEIGHT, 110)
    x = (np.arange(WIDTH) + 0.5) / CELLS_PER_UNIT
    y = (np.arange(HEIGHT) + 0.5) / CELLS_PER_UNIT
    far = np.clip((x - 0.9) / 1.05, 0, 1)
    depth = x[None, :] / (0.92 * side[:, None])
    for edge in (y, 2 - y):
        limit = (0.62 - 0.50 * far) * (1 + 0.35 * smooth_noise(rng, WIDTH, 90))
        depth = np.minimum(depth, edge[:, None] / limit[None, :])
    return np.maximum(depth, 1.2 * np.clip((x - 1.25) / 0.7, 0, 1)[None, :] ** 0.8)


def seeds(rng):
    found = []
    for _ in range(17):
        y = rng.uniform(0.02, 1.98)
        found.append((0.0, y, rng.uniform(-0.75, 0.75), rng.uniform(320, 640), rng.uniform(0, 380)))
    for _ in range(26):
        x = 1.62 * rng.uniform(0, 1) ** 1.15
        top = rng.random() < 0.5
        lean = rng.uniform(-0.8, 0.8)
        found.append((x, 2.0 if top else 0.0, (-1 if top else 1) * np.pi / 2 + lean, rng.uniform(150, 420) * (1 - 0.35 * x / 2), rng.uniform(0, 420)))
    for y, heading in ((0.0, 0.62), (2.0, -0.62)):
        found.append((0.0, y, heading + rng.uniform(-0.12, 0.12), 640, 0))
    return found


class Crystal:
    def __init__(self, seed):
        self.rng = np.random.default_rng(seed)
        self.owner = np.full((HEIGHT + 2 * MARGIN, WIDTH + 2 * MARGIN), -1, np.int32)
        self.depth = np.pad(reach_of_frost(self.rng), MARGIN, mode="edge")
        self.tips = {k: np.zeros(0) for k in ("x", "y", "heading", "curvature", "travelled", "life", "next_child", "sway", "deepest")}
        self.tips |= {k: np.zeros(0, int) for k in ("kind", "id", "parent", "piece")}
        self.waiting = seeds(self.rng)
        self.count = 0
        self.pieces = []

    def add(self, kind, x, y, heading, curvature, life, parent, step):
        n = len(x)
        if not n:
            return
        ids = np.arange(self.count, self.count + n)
        self.count += n
        first = len(self.pieces)
        self.pieces += [[kind[i], x[i], y[i], heading[i], curvature[i], 0.0, step] for i in range(n)]
        new = dict(x=x, y=y, heading=heading, curvature=curvature, travelled=np.zeros(n), life=life, kind=kind, id=ids, parent=parent,
                   next_child=SPACING[kind] * self.rng.uniform(0.3, 1.0, n), sway=self.rng.uniform(0, 7, n), deepest=self.rng.uniform(0.72, 1.18, n), piece=np.arange(first, first + n))
        self.tips = {k: np.concatenate([v, new[k]]) for k, v in self.tips.items()}

    def start_stems(self, step):
        ready = [s for s in self.waiting if s[4] <= step]
        self.waiting = [s for s in self.waiting if s[4] > step]
        for x, y, heading, life, _ in ready:
            bend = self.rng.choice([-1, 1]) * self.rng.uniform(0.0015, 0.0055)
            self.add(np.array([STEM]), np.array([x * CELLS_PER_UNIT]), np.array([y * CELLS_PER_UNIT]), np.array([heading]),
                     np.array([bend]), np.array([life]), np.array([-1]), step)

    def cell(self, x, y):
        return np.clip(y.astype(int) + MARGIN, 0, HEIGHT + 2 * MARGIN - 1), np.clip(x.astype(int) + MARGIN, 0, WIDTH + 2 * MARGIN - 1)

    def grow(self, step):
        t = self.tips
        if not len(t["x"]):
            return
        speed = SPEED[t["kind"]]
        t["heading"] += t["curvature"] * speed
        t["x"] += np.cos(t["heading"]) * speed
        t["y"] += np.sin(t["heading"]) * speed
        t["travelled"] += speed
        for i, length in zip(t["piece"], t["travelled"]):
            self.pieces[i][5] = length
        self.owner[self.cell(t["x"], t["y"])] = t["id"]
        blocked = np.zeros(len(t["x"]), bool)
        for share in (0.55, 1.0):
            for turn in (-0.45, 0.0, 0.45):
                ahead = LOOK_AHEAD[t["kind"]] * share
                there = self.owner[self.cell(t["x"] + np.cos(t["heading"] + turn) * ahead, t["y"] + np.sin(t["heading"] + turn) * ahead)]
                blocked |= (there >= 0) & (there != t["id"]) & (there != t["parent"])
        inside = (t["x"] > -8) & (t["y"] > -8) & (t["y"] < HEIGHT + 8) & (t["x"] < WIDTH + 8)
        alive = ~blocked & inside & (t["travelled"] < t["life"]) & (self.depth[self.cell(t["x"], t["y"])] < t["deepest"])
        self.branch(step)
        self.tips = {k: v[np.concatenate([alive, np.ones(len(v) - len(alive), bool)])] for k, v in self.tips.items()}
        self.next_pieces(step)

    def branch(self, step):
        t = self.tips
        ready = np.flatnonzero((t["travelled"] >= t["next_child"]) & (t["travelled"] < t["life"]))
        t["next_child"][ready] += SPACING[t["kind"][ready]] * self.rng.uniform(0.70, 1.35, len(ready))
        r, of_barb = ready, t["kind"][ready] == FEATHER
        for side in (-1, 1):
            n = len(r)
            kind = np.where(of_barb, BARB, np.where(self.rng.random(n) < LIMB_SHARE, LIMB, FEATHER))
            heading = t["heading"][r] + side * SIDE_ANGLE[t["kind"][r]] * self.rng.uniform(0.92, 1.08, n)
            lobes = 0.62 + 0.38 * np.sin(t["travelled"][r] * 0.055 + t["sway"][r] + side)
            life = np.select([kind == BARB, kind == LIMB], [self.rng.uniform(5, 18, n), self.rng.uniform(130, 330, n)],
                             np.clip(150 * lobes * self.rng.uniform(0.25, 1.15, n) ** 0.7 * np.clip((1.2 - self.depth[self.cell(t["x"][r], t["y"][r])]) / 0.55, 0.15, 1), 14, LONGEST - 1))
            curvature = np.select([kind == BARB, kind == LIMB], [0 * life, side * self.rng.uniform(-0.0065, 0.001, n)], -side * self.rng.uniform(0.0015, 0.0042, n))
            missing = self.rng.random(n) > 0.97
            at_the_joint = (t["kind"][r] <= LIMB) & (t["travelled"][r] < 5)
            keep = ~missing & ~at_the_joint
            self.add(kind[keep], t["x"][r][keep], t["y"][r][keep], heading[keep], curvature[keep], life[keep], t["id"][r][keep], step)

    def next_pieces(self, step):
        t = self.tips
        long = np.flatnonzero((t["kind"] <= LIMB) & (t["travelled"] >= PIECE))
        for i in long:
            t["curvature"][i] = np.clip(t["curvature"][i] * 1.10 + self.rng.normal(0, 0.0007), -0.0125, 0.0125)
            t["life"][i] -= t["travelled"][i]
            t["next_child"][i] -= t["travelled"][i]
            t["travelled"][i] = 0
            t["piece"][i] = len(self.pieces)
            self.pieces.append([t["kind"][i], t["x"][i], t["y"][i], t["heading"][i], t["curvature"][i], 0.0, step])

    def grown(self):
        for step in range(STEPS):
            self.start_stems(step)
            self.grow(step)
        pieces = np.array(self.pieces)
        return pieces[pieces[:, 5] >= 2.0]


def packed(kind, x, y, heading, curvature, length, birth):
    fine_x = np.clip(np.round((x / CELLS_PER_UNIT + 0.05) / 2.1 * 4095), 0, 4095).astype(int)
    fine_y = np.clip(np.round((y / CELLS_PER_UNIT + 0.05) / 2.1 * 4095), 0, 4095).astype(int)
    turn = np.round(heading / (2 * np.pi) % 1 * 4096).astype(int) % 4096
    birth = np.clip(np.round(birth / STEPS * 4095), 0, 4095).astype(int)
    bend = np.round((curvature / LARGEST_CURVATURE * 0.5 + 0.5) * 254).astype(int)
    reach = np.round(np.clip(length / LONGEST, 0, 1) * 255).astype(int)
    pairs = [(fine_x, fine_y), (turn, birth)]
    texels = [np.stack([a >> 4, (a & 15) << 4 | b >> 8, b & 255], 1) for a, b in pairs]
    return np.stack(texels + [np.stack([bend, reach, kind.astype(int)], 1)], 1).astype(np.uint8)


def main():
    panels = [Crystal(seed).grown() for seed in PANEL_SEEDS]
    stiff = [p[p[:, 0] < BARB] for p in panels]
    barbs = [p[p[:, 0] == BARB] for p in panels]
    rows = []
    for name, groups in (("curved", stiff), ("barbs", barbs)):
        size = max(len(g) for g in groups)
        print(name, [len(g) for g in groups], "instances", len(PANEL_SEEDS) * size)
        both = np.zeros((size, len(PANEL_SEEDS), TEXELS_PER_BRANCH, 3), np.uint8)
        for panel, g in enumerate(groups):
            both[:len(g), panel] = packed(*g.T)
        rows.append(both.reshape(-1, TEXELS_PER_BRANCH, 3))
    texels = np.concatenate(rows).reshape(-1, 3)
    height = -(-len(texels) // TEXELS_PER_ROW)
    image = np.zeros((height * TEXELS_PER_ROW, 3), np.uint8)
    image[:len(texels)] = texels
    Image.fromarray(image.reshape(height, TEXELS_PER_ROW, 3)).save(pathlib.Path(__file__).parent / "branches.png", optimize=True)


if __name__ == "__main__":
    main()
