#!/usr/bin/env python3
import pathlib
import numpy as np
from PIL import Image
from scipy.spatial import cKDTree

HERE = pathlib.Path(__file__).parent
SEED = 3
CELLS_PER_UNIT = 500
HALF_WIDTH = 2.45
WIDTH, HEIGHT = int(2 * HALF_WIDTH * CELLS_PER_UNIT), 2 * CELLS_PER_UNIT
MARGIN = 90
STEPS = 1400
SPINE, LIMB, FEATHER = range(3)
SPEED = np.array([1.0, 0.8, 0.6])
LOOK_AHEAD = np.array([6.0, 5.0, 3.0])
PIECE = 26.0
SHORTEST, LONGEST, SHORTEST_SPINE = 3.0, 160.0, 45.0
LARGEST_CURVATURE = 0.06
SCRATCHES = ((-2.3, -0.5, -0.9, 0.25), (-0.3, -0.75, 0.9, 0.35), (1.1, 0.2, 2.4, -0.45))
TEXELS_PER_ROW, TEXELS_PER_PIECE = 768, 3
TILE, GRAINS_PER_SIDE = 384, 96
NOBODY = -1
MOST_CRYSTALS = 100000
REACH_OF_STRAYS = 1.6
BELOW_THE_PANE = -1.13


def smooth_noise(rng, points, spacing):
    knots = rng.uniform(-1, 1, int(points / spacing) + 3)
    at = np.arange(points) / spacing
    k, f = at.astype(int), at % 1
    f = f * f * (3 - 2 * f)
    return knots[k] * (1 - f) + knots[k + 1] * f


def seed(x, y, degrees, life, size, turn_degrees, birth, reach=1.0, kind=SPINE):
    return dict(kind=kind, reach=reach, x=x, y=y, heading=np.radians(degrees), life=life, size=size, bend=np.radians(turn_degrees) / life, birth=birth)


def draught(x, y):
    return np.sin(x * 1.7 + 0.6) + 0.6 * np.sin(y * 2.3 - x * 0.8)


def seeds(rng):
    found = []

    def bundle(x, y, degrees, spread, count, life, size, birth):
        with_draught = -1 if draught(x, y) > 0 else 1
        for _ in range(count):
            sense = with_draught if rng.random() < 0.8 else -with_draught
            found.append(seed(x + rng.uniform(-0.03, 0.03), y, degrees + rng.uniform(-spread, spread), life * rng.uniform(0.6, 1.2), size * rng.uniform(0.8, 1.2),
                              sense * rng.uniform(70, 190), birth + rng.uniform(0, 60)))

    for x in np.arange(-HALF_WIDTH, HALF_WIDTH, 0.30):
        great = rng.random() < 0.5
        life, size, birth = (rng.uniform(900, 1500), rng.uniform(115, 150), rng.uniform(0, 60)) if great else (rng.uniform(300, 600), 85, rng.uniform(150, 350))
        bundle(x + rng.uniform(-0.1, 0.1), BELOW_THE_PANE, 90 + 45 * draught(x, -1) + rng.uniform(-15, 15), 34, 3, life, size, birth)
    for side in (-1, 1):
        for y in (-0.75, -0.35, 0.05):
            bundle(side * (HALF_WIDTH + 0.03), y, 90 + side * rng.uniform(40, 80), 20, 2, rng.uniform(900, 1400), 120, rng.uniform(0, 120))
    for x0, y0, x1, y1 in SCRATCHES:
        along = np.degrees(np.arctan2(y1 - y0, x1 - x0))
        for u in np.arange(0, 1, 0.09):
            side = rng.choice([-1, 1])
            found.append(seed(x0 + (x1 - x0) * u, y0 + (y1 - y0) * u, along + side * rng.uniform(20, 60), rng.uniform(350, 800), rng.uniform(75, 120), side * rng.uniform(70, 190), rng.uniform(40, 420)))
    for _ in range(150):
        bundle(rng.uniform(-HALF_WIDTH, HALF_WIDTH), rng.uniform(-0.9, 0.4), rng.uniform(0, 180), 50, 2, rng.uniform(180, 420), 70, rng.uniform(350, 950))
    for _ in range(300):
        height = rng.uniform(0, 1) ** 1.5
        x, y, first = rng.uniform(-HALF_WIDTH, HALF_WIDTH), 0.05 + 0.75 * height, rng.uniform(0, 360)
        for needle in range(5):
            found.append(seed(x, y, first + 72 * needle + rng.uniform(-30, 30), rng.uniform(16, 60) * (1 - 0.6 * height), 1, rng.uniform(-60, 60), rng.uniform(200, 1000), REACH_OF_STRAYS, FEATHER))
    return sorted(found, key=lambda s: s["birth"])


class Pane:
    def __init__(self):
        self.rng = np.random.default_rng(SEED)
        self.owner = np.full((HEIGHT + 2 * MARGIN, WIDTH + 2 * MARGIN), NOBODY, np.int32)
        columns = WIDTH + 2 * MARGIN
        self.upper_edge = (1.52 + 0.24 * smooth_noise(self.rng, columns, 420) + 0.10 * smooth_noise(self.rng, columns, 130)) * CELLS_PER_UNIT
        self.waiting = seeds(self.rng)
        self.parent_of = np.full(MOST_CRYSTALS, NOBODY)
        self.tips, self.count, self.pieces = {}, 0, []

    def start_piece(self, tip, step):
        t = self.tips
        t["travelled"][tip], t["piece"][tip] = 0, len(self.pieces)
        self.pieces.append([t[k][tip] for k in ("kind", "x", "y", "heading", "curvature")] + [0.0, step, step, t["tone"][tip], t["root"][tip]])

    def add(self, step, **new):
        n = len(new["x"])
        new |= dict(id=np.arange(self.count, self.count + n), gone=np.zeros(n), travelled=np.zeros(n), curvature=new["bend"] * 0.5, piece=np.zeros(n, int),
                    next_feather=self.rng.uniform(1, 5, n), next_limb=self.rng.uniform(14, 40, n), side=self.rng.choice([-1, 1], n))
        before = len(self.tips["x"]) if self.tips else 0
        self.tips = {k: np.concatenate([self.tips[k], v]) if self.tips else v for k, v in new.items()}
        self.parent_of[self.count:self.count + n] = new["parent"]
        self.count += n
        self.tips["root"] = np.where(self.tips["root"] == NOBODY, self.tips["id"], self.tips["root"])
        for tip in range(before, before + n):
            self.start_piece(tip, step)

    def cell(self, x, y):
        return np.clip(y.astype(int) + MARGIN, 0, HEIGHT + 2 * MARGIN - 1), np.clip(x.astype(int) + MARGIN, 0, WIDTH + 2 * MARGIN - 1)

    def start_crystals(self, step):
        while self.waiting and self.waiting[0]["birth"] <= step:
            s = self.waiting.pop(0)
            x, y = np.array([(s["x"] + HALF_WIDTH) * CELLS_PER_UNIT]), np.array([(s["y"] + 1) * CELLS_PER_UNIT])
            if self.owner[self.cell(x, y)][0] == NOBODY:
                rest = {k: np.array([float(s[k])]) for k in ("heading", "life", "size", "bend", "reach")}
                self.add(step, x=x, y=y, **rest, kind=np.array([s["kind"]]), parent=np.array([NOBODY]), root=np.array([NOBODY]), tone=self.rng.random(1))

    def meets_another(self):
        t = self.tips
        met = np.zeros(len(t["x"]), bool)
        for share in (0.5, 1.0):
            for turn in (-0.55, 0.0, 0.55):
                ahead = LOOK_AHEAD[t["kind"]] * share
                there = self.owner[self.cell(t["x"] + np.cos(t["heading"] + turn) * ahead, t["y"] + np.sin(t["heading"] + turn) * ahead)]
                of_same_stem = (t["kind"] == FEATHER) & (self.parent_of[there] == t["parent"])
                met |= (there != NOBODY) & (there != t["id"]) & (there != t["parent"]) & ~of_same_stem
        return met

    def grow(self, step):
        self.start_crystals(step)
        t = self.tips
        if not t or not len(t["x"]):
            return
        speed = SPEED[t["kind"]]
        t["heading"] += t["curvature"] * speed
        t["x"] += np.cos(t["heading"]) * speed
        t["y"] += np.sin(t["heading"]) * speed
        t["travelled"] += speed
        t["gone"] += speed
        for piece, length in zip(t["piece"], t["travelled"]):
            self.pieces[piece][5], self.pieces[piece][7] = length, step
        self.owner[self.cell(t["x"], t["y"])] = t["id"]
        edge = self.upper_edge[self.cell(t["x"], t["y"])[1]] * t["reach"] * (1 + 0.06 * np.sin(t["id"] * 1.7))
        inside = (t["x"] > -45) & (t["x"] < WIDTH + 45) & (t["y"] > -70) & (t["y"] < edge)
        growing = ~self.meets_another() & inside & (t["gone"] < t["life"])
        self.branch(step, growing)
        self.tips = {k: v[np.concatenate([growing, np.ones(len(v) - len(growing), bool)])] for k, v in self.tips.items()}
        self.bend_stems(step)

    def branch(self, step, growing):
        rng, t = self.rng, self.tips
        stems = growing & (t["kind"] <= LIMB)
        limbs = np.flatnonzero(stems & (t["gone"] >= t["next_limb"]) & (t["life"] - t["gone"] > 60) & (t["size"] > 24))
        t["next_limb"][limbs] += rng.uniform(0.4, 1.1, len(limbs)) * t["size"][limbs]
        t["side"][limbs] *= -1
        ready = np.flatnonzero(stems & (t["gone"] >= t["next_feather"]))
        t["next_feather"][ready] += rng.uniform(3.6, 7.0, len(ready))
        for side in (-1, 1):
            r = ready[rng.random(len(ready)) < 0.93]
            n, u = len(r), t["gone"][r] / t["life"][r]
            outer = np.where(np.sign(t["bend"][r]) == side, 0.62, 1.25)
            pulse = 0.8 + 0.35 * np.sin(t["gone"][r] * 0.13 + t["id"][r])
            life = np.clip(t["size"][r] * rng.uniform(0.5, 1.25, n) * (1 - 0.55 * u) * pulse * outer, 9, LONGEST - 1)
            bend = side * np.radians(rng.uniform(50, 105, n)) / np.maximum(life, 40)
            self.add(step, x=t["x"][r], y=t["y"][r], heading=t["heading"][r] + side * np.radians(rng.uniform(4, 16, n)), life=life, size=np.ones(n), bend=bend,
                     kind=np.full(n, FEATHER), parent=t["id"][r], root=t["root"][r], tone=t["tone"][r], reach=t["reach"][r])
        n, side = len(limbs), t["side"][limbs]
        life = (t["life"][limbs] - t["gone"][limbs]) * rng.uniform(0.3, 0.75, n)
        self.add(step, x=t["x"][limbs], y=t["y"][limbs], heading=t["heading"][limbs] + side * np.radians(rng.uniform(14, 26, n)), life=life,
                 size=t["size"][limbs] * rng.uniform(0.45, 0.7, n), bend=side * np.radians(rng.uniform(50, 160, n)) / life, kind=np.full(n, LIMB),
                 parent=t["id"][limbs], root=t["root"][limbs], tone=t["tone"][limbs], reach=t["reach"][limbs])

    def bend_stems(self, step):
        t = self.tips
        for tip in np.flatnonzero((t["kind"] <= LIMB) & (t["travelled"] >= PIECE)):
            u = t["gone"][tip] / t["life"][tip]
            t["curvature"][tip] = np.clip(t["bend"][tip] * (0.7 + 1.5 * u ** 2) + self.rng.normal(0, 0.0007), -0.055, 0.055)
            self.start_piece(tip, step)

    def frozen(self):
        for step in range(STEPS):
            self.grow(step)
        pieces = np.array(self.pieces)
        kind, length, root = pieces[:, 0], pieces[:, 5], pieces[:, 9].astype(int)
        spine = np.bincount(root, np.where(kind == SPINE, length, 0))[root]
        lone_needle = np.bincount(root, kind == SPINE)[root] == 0
        pieces = pieces[(length >= SHORTEST) & (lone_needle | (spine >= SHORTEST_SPINE))]
        return pieces[np.argsort(-pieces[:, 0], kind="stable"), :9]


def whole(value, bits):
    largest = 2 ** bits - 1
    return np.clip(np.round(value * largest), 0, largest).astype(int)


def packed(kind, x, y, heading, curvature, length, first_step, last_step, tone):
    wide = [whole((x / CELLS_PER_UNIT + 0.15) / 5.2, 16), whole((y / CELLS_PER_UNIT + 0.15) / 2.3, 16), whole(heading / (2 * np.pi) % 1, 16)]
    narrow = [first_step / STEPS, last_step / STEPS, curvature / LARGEST_CURVATURE / 2 + 0.5, length / LONGEST, tone]
    return np.stack([part for w in wide for part in (w >> 8, w & 255)] + [whole(n, 8) for n in narrow] + [kind.astype(int)], 1).astype(np.uint8)


def grains():
    rng = np.random.default_rng(SEED)
    count, pixels = GRAINS_PER_SIDE ** 2, (np.arange(TILE) + 0.5) / TILE
    cells = np.stack(np.meshgrid(np.arange(GRAINS_PER_SIDE), np.arange(GRAINS_PER_SIDE)), -1).reshape(-1, 2)
    middles = (cells + rng.uniform(0, 1, (count, 2))) / GRAINS_PER_SIDE
    around = np.concatenate([middles + (dx, dy) for dx in (-1, 0, 1) for dy in (-1, 0, 1)])
    distance, nearest = cKDTree(around).query(np.stack(np.meshgrid(pixels, pixels), -1), k=2)
    body = np.clip((distance[..., 1] - distance[..., 0]) * GRAINS_PER_SIDE / 0.45, 0, 1)
    grain = nearest[..., 0] % count
    own = rng.uniform(0, 1, count)
    doubled_angle, brightness = rng.uniform(-1.8, 1.8, count), 0.28 + 0.27 * own ** 2
    along = np.stack([np.cos(doubled_angle), np.sin(doubled_angle)], -1) * brightness[:, None] * 0.5 + 0.5
    return np.concatenate([along[grain], own[grain, None], body[..., None]], -1)


def main():
    Image.fromarray(whole(grains(), 8).astype(np.uint8)[::-1]).save(HERE / "grains.png", optimize=True)
    pieces = Pane().frozen()
    print(len(pieces), "pieces")
    rows = -(-len(pieces) * TEXELS_PER_PIECE // TEXELS_PER_ROW)
    image = np.zeros((rows * TEXELS_PER_ROW, 4), np.uint8)
    image[:len(pieces) * TEXELS_PER_PIECE] = packed(*pieces.T).reshape(-1, 4)
    Image.fromarray(image.reshape(rows, TEXELS_PER_ROW, 4)).save(HERE / "branches.png", optimize=True)


if __name__ == "__main__":
    main()
