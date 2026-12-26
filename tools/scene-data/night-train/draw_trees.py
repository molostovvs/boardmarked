#!/usr/bin/env python3
import math, sys
import numpy as np
from PIL import Image, ImageDraw

CELL, COLUMNS, ROWS, CHANNELS, OVERSAMPLING = 384, 3, 2, 3, 4
SIDE = CELL * OVERSAMPLING
GROUND, TOP = 0.985, 0.03


class Sheet:
    def __init__(self):
        self.image = Image.new("L", (SIDE, SIDE), 0)
        self.draw = ImageDraw.Draw(self.image)

    def pixel(self, point):
        return (0.5 + point[0]) * SIDE, (GROUND - point[1] * (GROUND - TOP)) * SIDE

    def limb(self, start, end, radius):
        width = max(1, round(2 * radius * SIDE))
        a, b = self.pixel(start), self.pixel(end)
        self.draw.line([a, b], fill=255, width=width)
        if width > 3:
            r = width / 2
            self.draw.ellipse([b[0] - r, b[1] - r, b[0] + r, b[1] + r], fill=255)

    def leaf(self, center, size, angle):
        x, y = self.pixel(center)
        c, s, long, short = math.cos(angle), math.sin(angle), size * SIDE, 0.55 * size * SIDE
        self.draw.polygon([(x + c * long, y + s * long), (x - s * short, y + c * short), (x - c * long, y - s * long), (x + s * short, y - c * short)], fill=255)

    def small(self):
        cell = np.array(self.image.resize((CELL, CELL), Image.BOX))
        cell[round(GROUND * CELL):] = 0
        return cell


def crown_points(rng, lobes, count):
    centers, radii = np.array([l[:3] for l in lobes]), np.array([l[3:] for l in lobes])
    volume = radii.prod(1)
    chosen = rng.choice(len(lobes), count, p=volume / volume.sum())
    direction = rng.normal(size=(count, 3))
    direction /= np.linalg.norm(direction, axis=1, keepdims=True)
    return centers[chosen] + direction * radii[chosen] * (rng.random((count, 1)) ** 0.4)


def grow(rng, targets, stems, step=0.014, reach=0.30, arrive=0.024):
    nodes, parents = [np.array([x, 0.0, 0.0]) for x in stems], [-1] * len(stems)
    lowest = targets[:, 1].min()
    for i in range(len(stems)):
        last = i
        while nodes[last][1] < lowest:
            nodes.append(nodes[last] + np.array([rng.normal(0, 0.12) + 0.8 * stems[i], 1, 0]) * step)
            parents.append(last)
            last = len(nodes) - 1
    left = targets.copy()
    for _ in range(260):
        if not len(left):
            break
        here = np.array(nodes)
        away = np.linalg.norm(left[:, None] - here[None], axis=2)
        nearest = away.argmin(1)
        distance = away[np.arange(len(left)), nearest]
        grew = False
        for node in np.unique(nearest[distance < reach]):
            pull = left[(nearest == node) & (distance < reach)] - here[node]
            pull = (pull / np.linalg.norm(pull, axis=1, keepdims=True)).mean(0) + rng.normal(0, 0.16, 3)
            nodes.append(here[node] + pull / np.linalg.norm(pull) * step)
            parents.append(int(node))
            grew = True
        here = np.array(nodes)
        left = left[np.linalg.norm(left[:, None] - here[None], axis=2).min(1) > arrive]
        if not grew:
            break
    return np.array(nodes), np.array(parents)


def tree(seed, lobes, stems=(0.0,), points=700, leaves=16, leaf=0.0052, spread=0.013, trunk=0.013):
    rng, sheet = np.random.default_rng(seed), Sheet()
    nodes, parents = grow(rng, crown_points(rng, lobes, points), stems)
    load = np.zeros(len(nodes))
    children = np.bincount(parents[parents >= 0], minlength=len(nodes))
    load[children == 0] = 1.0
    for i in range(len(nodes) - 1, -1, -1):
        if parents[i] >= 0:
            load[parents[i]] += load[i]
    radius = np.maximum(trunk * (load / load.max()) ** 0.46, 0.0007)
    for i, parent in enumerate(parents):
        if parent >= 0:
            sheet.limb(nodes[parent], nodes[i], radius[i])
    for i in np.flatnonzero(load <= 3.0):
        for _ in range(3):
            sheet.limb(nodes[i], nodes[i] + rng.normal(0, 0.011, 3) + [0, 0.004, 0], 0.0005)
        for _ in range(rng.poisson(leaves * rng.gamma(2.0, 0.5))):
            sheet.leaf(nodes[i] + rng.normal(0, spread, 3), leaf * rng.uniform(0.6, 1.3), rng.uniform(0, math.pi))
    return sheet.small()


def spruce(seed, width, ragged):
    rng, sheet = np.random.default_rng(seed), Sheet()
    sheet.limb((0, 0), (0, 0.985), 0.0014)
    sheet.limb((0, 0), (0, 0.5), 0.0065)
    sheet.limb((0, 0), (0, 0.8), 0.0045)
    height = 0.07
    while height < 0.965:
        whorl = rng.uniform(1.0 - ragged, 1.08)
        for side in (-1, 1):
            for _ in range(2):
                reach = width * (1.0 - height) ** 1.12 * whorl * rng.uniform(0.78, 1.0) + 0.002
                start, droop = height + rng.uniform(-0.008, 0.008), rng.uniform(0.16, 0.42)
                last = (0.0, start)
                for t in np.linspace(0.08, 1.0, 14):
                    point = (side * reach * t, start - droop * reach * t + 0.22 * reach * t ** 3)
                    sheet.limb(last, point, 0.0011)
                    for _ in range(4):
                        hang = rng.uniform(0.35, 1.0) * (0.010 + 0.034 * (1 - height)) * (1.15 - t)
                        sheet.limb(point, (point[0] + side * rng.uniform(-0.002, 0.008), point[1] - hang - 0.002), 0.0010)
                    last = point
        height += rng.uniform(0.010, 0.022) * (1.25 - height)
    return sheet.small()


def dome(seed, base, top, width, count, bump, lean=0.0):
    rng = np.random.default_rng(seed)
    middle, half = 0.5 * (base + top), 0.5 * (top - base)
    lobes = [(0.0, middle, 0.0, 0.80 * width, 0.84 * half, 0.80 * width)]
    for i in range(count):
        up = -0.85 + 1.6 * (i + rng.random()) / count
        around = rng.uniform(0, 2 * math.pi)
        out = width * math.sqrt(max(1.0 - up * up, 0.0)) * rng.uniform(0.62, 0.96)
        r = bump * rng.uniform(0.6, 1.4)
        lobes.append((out * math.cos(around) + lean * up, middle + half * up, out * math.sin(around), r, 0.72 * r, r))
    return lobes


SPRITES = [
    lambda: tree(3, dome(1, 0.13, 0.93, 0.30, 15, 0.085), points=1500, leaves=13, trunk=0.011),
    lambda: tree(5, dome(8, 0.10, 0.84, 0.37, 17, 0.095, 0.05), points=1700, leaves=10, trunk=0.012),
    lambda: tree(7, dome(12, 0.18, 0.95, 0.22, 13, 0.075, -0.04), points=1200, leaves=12, trunk=0.009),
    lambda: tree(9, dome(4, 0.17, 0.92, 0.33, 14, 0.085), points=1700, leaves=0.9, leaf=0.0042, trunk=0.011),
    lambda: tree(11, dome(21, 0.20, 0.94, 0.24, 12, 0.08), points=1500, leaves=0.4, leaf=0.0040, trunk=0.009),
    lambda: tree(13, dome(6, 0.16, 0.88, 0.36, 16, 0.10, 0.07), points=1500, leaves=4.5, leaf=0.0046, trunk=0.011),
    lambda: tree(15, dome(9, 0.03, 0.97, 0.105, 24, 0.036), points=1400, leaves=8, leaf=0.0044, trunk=0.008),
    lambda: tree(17, dome(14, 0.03, 0.97, 0.085, 24, 0.030), points=1200, leaves=6, leaf=0.0044, trunk=0.007),
    lambda: spruce(19, 0.23, 0.35),
    lambda: spruce(23, 0.18, 0.5),
    lambda: spruce(29, 0.27, 0.4),
    lambda: tree(31, dome(17, 0.22, 0.95, 0.19, 13, 0.070, 0.05), points=1100, leaves=3.6, leaf=0.0040, trunk=0.007),
    lambda: tree(37, dome(25, -0.42, 0.52, 0.36, 26, 0.080), stems=(-0.24, -0.09, 0.05, 0.21), points=1700, leaves=9, trunk=0.004),
    lambda: tree(41, dome(28, -0.36, 0.38, 0.385, 26, 0.060), stems=(-0.3, -0.12, 0.1, 0.27), points=1500, leaves=6, trunk=0.003),
    lambda: tree(43, dome(33, -0.36, 0.64, 0.34, 22, 0.075), stems=(-0.12, 0.02, 0.15), points=1600, leaves=2.4, trunk=0.004),
    lambda: tree(47, dome(35, 0.08, 0.86, 0.38, 18, 0.09, -0.06), stems=(-0.05, 0.06), points=1700, leaves=11, trunk=0.010),
    lambda: tree(53, dome(41, 0.12, 0.96, 0.25, 14, 0.09, 0.04), points=1400, leaves=12, trunk=0.010),
    lambda: tree(59, dome(44, 0.14, 0.92, 0.30, 15, 0.085, 0.03), points=1600, leaves=2.0, leaf=0.0042, trunk=0.010),
]

if len(sys.argv) != 2:
    sys.exit("usage: draw_trees.py scenes/night-train/trees.png")
atlas = np.zeros((ROWS * CELL, COLUMNS * CELL, CHANNELS), np.uint8)
for i, sprite in enumerate(SPRITES):
    channel, cell = divmod(i, COLUMNS * ROWS)
    row, column = divmod(cell, COLUMNS)
    atlas[row * CELL:(row + 1) * CELL, column * CELL:(column + 1) * CELL, channel] = sprite()
Image.fromarray(atlas).save(sys.argv[1], optimize=True)
