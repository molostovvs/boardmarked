#!/usr/bin/env python3
import argparse
import pathlib

import numpy as np
from PIL import Image
from scipy.spatial import Voronoi, cKDTree

UNITS_PER_HEIGHT = 8192
CORNER_UNITS_PER_STAR_UNIT = 8
PERIOD = np.array([6, 8]) * UNITS_PER_HEIGHT
CORNERS = 12
SMALLEST_GAP, LARGEST_GAP = 0.052, 0.360
CALM = 0.75
GAP_SPREAD = 0.62, 1.25
CLUSTERS_ACROSS, DRIFT, DRIFT_WIDTH, UNEVEN, UNEVEN_WIDTH = 3, 0.45, 1.6, 0.45, 0.45
SAMPLES_PER_HEIGHT = 32
SEED = 20


def smooth_field(random, size, width):
    waves = np.stack(np.meshgrid(*(np.fft.fftfreq(n) * SAMPLES_PER_HEIGHT for n in size), indexing="ij"), -1)
    spectrum = np.fft.fft2(random.normal(size=size)) * np.exp(-5.0 * width**2 * (waves**2).sum(-1))
    field = np.fft.ifft2(spectrum).real
    return field / field.std()


def emptiness(random):
    size = PERIOD // UNITS_PER_HEIGHT * SAMPLES_PER_HEIGHT
    along = np.arange(size[0])[:, None] / size[0]
    drift = DRIFT * smooth_field(random, size, DRIFT_WIDTH)
    field = np.sin(2.0 * np.pi * (CLUSTERS_ACROSS * along + drift)) + UNEVEN * smooth_field(random, size, UNEVEN_WIDTH)
    ranks = np.empty(field.size)
    ranks[np.argsort(field, axis=None)] = np.linspace(0.0, 1.0, field.size)
    return ranks.reshape(size)


def wrapped_distance(a, b):
    offset = np.abs(a - b)
    return np.hypot(*np.minimum(offset, PERIOD - offset).T)


def scatter_stars(random):
    field = emptiness(random)
    places = random.integers(0, PERIOD, size=(150000, 2))
    share = field[tuple((places * SAMPLES_PER_HEIGHT // UNITS_PER_HEIGHT).T)]
    gaps = UNITS_PER_HEIGHT * SMALLEST_GAP * (LARGEST_GAP / SMALLEST_GAP) ** share**CALM * random.uniform(*GAP_SPREAD, len(places))
    tree = cKDTree(places, boxsize=PERIOD)
    taken = np.zeros(len(places), dtype=bool)
    for i, gap in enumerate(gaps):
        near = np.array(tree.query_ball_point(places[i], gaps.max()))
        near = near[taken[near]]
        taken[i] = np.all(wrapped_distance(places[near], places[i]) >= np.maximum(gap, gaps[near]) * 0.5 + gap * 0.5)
    stars = places[taken]
    return stars[np.argsort(stars[:, 1], kind="stable")]


def corners_of_cells(stars):
    copies = np.array([(0, 0)] + [(x, y) for x in (-1, 0, 1) for y in (-1, 0, 1) if (x, y) != (0, 0)]) * PERIOD
    diagram = Voronoi((stars[None] + copies[:, None]).reshape(-1, 2))
    fine = np.round(diagram.vertices * CORNER_UNITS_PER_STAR_UNIT).astype(np.int64)
    for i, star in enumerate(stars):
        offsets = fine[diagram.regions[diagram.point_region[i]]] - star * CORNER_UNITS_PER_STAR_UNIT
        yield offsets[np.argsort(np.arctan2(offsets[:, 1], offsets[:, 0]))]


def as_bytes(numbers):
    unsigned = np.asarray(numbers, dtype=np.int64)
    assert unsigned.min() >= 0 and unsigned.max() < 65536
    return np.stack([unsigned[..., 0] >> 8, unsigned[..., 0] & 255, unsigned[..., 1] >> 8, unsigned[..., 1] & 255], -1).astype(np.uint8)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="Scatters stars on a sky that repeats and stores the Voronoi cell of each one.")
    parser.add_argument("output", type=pathlib.Path, help="a .png file")
    output = parser.parse_args().output
    stars = scatter_stars(np.random.default_rng(SEED))
    cells = list(corners_of_cells(stars))
    most = max(map(len, cells))
    reach = max(np.hypot(*cell.T).max() for cell in cells) / CORNER_UNITS_PER_STAR_UNIT / UNITS_PER_HEIGHT
    print(f"{len(stars)} stars, at most {most} corners, the farthest {reach:.3f} heights from its star")
    assert most <= CORNERS
    filled = np.stack([np.resize(cell, (CORNERS, 2)) for cell in cells], 1)
    counts = np.array([(len(cell), 0) for cell in cells])
    rows = np.concatenate([as_bytes(stars)[None], as_bytes(counts)[None], as_bytes(filled + 32768)])
    Image.fromarray(rows[::-1]).save(output, optimize=True)
