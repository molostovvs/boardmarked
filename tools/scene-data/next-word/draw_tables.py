#!/usr/bin/env python3
import argparse
import pathlib
from collections import defaultdict

import numpy as np
from PIL import Image, ImageDraw, ImageFont

from attention import PUNCTUATION, attention_threads
from futures import DEPTH, THREADS, all_changes
from poem import POEM, VOCABULARY

WIDTH_OF_FUTURES = 1200
LARGEST_HEIGHT = 2.0
LABELED_COLUMNS = 4
LEAST_SHARE_OF_A_LABEL = 0.025
SMALLEST_LABEL = 0.55
FAN_IN_EMS = 14.0
WIDENING = (2.1, 1.05)
UNLABELED = 255

EM = 40
CELL = (256, 56)
CELLS_ACROSS = 3
SUPERSAMPLING = 4
REACH_OF_DISTANCE = 5.0


def two_bytes(heights):
    values = np.round((np.clip(heights / LARGEST_HEIGHT, -1, 1) + 1) * 32767.5).astype(np.uint32)
    return np.stack([values >> 8, values & 255], axis=-1).astype(np.uint8)


def widening(column):
    return 1 - np.exp(-(column / WIDENING[0]) ** WIDENING[1])


def label_sizes(groups, heights, seen, first_column):
    sizes = {}
    for column in range(first_column, LABELED_COLUMNS):
        placed = []
        candidates = [(sum(seen[rows]), path) for path, rows in groups.items() if len(path) == column + 1
                      and (column == first_column or path[-1] not in PUNCTUATION)]
        for number, path in sorted(candidates, reverse=True):
            share = number / THREADS
            if share < LEAST_SHARE_OF_A_LABEL:
                break
            size = SMALLEST_LABEL + (1 - SMALLEST_LABEL) * share ** 0.6
            rows = [row for row in groups[path] if seen[row]]
            y = heights[rows, column].mean() * widening(column + 0.75 - first_column) * FAN_IN_EMS
            if all(abs(y - other) > 0.45 * (size + other_size) for other, other_size in placed):
                placed.append((y, size))
                sizes[path] = size
    return sizes


def labels_of_change(step, change):
    groups = defaultdict(list)
    for row, path in enumerate(change.paths):
        for column in range(LABELED_COLUMNS):
            groups[path[:column + 1]].append(row)
    chosen = (POEM[(step + 1) % len(POEM)],)
    before = label_sizes(groups, change.before, change.seen_before, 0)
    after = label_sizes(groups, change.after, change.seen_after, 1) | {chosen: 1.0}
    labels = [((POEM[step],), 0, 0.0, 0.0, 1.0, 1.0)]
    numbers = np.full((len(change.paths), 4), UNLABELED, dtype=np.uint8)
    for path in [path for path in groups if path in before or path in after]:
        rows = groups[path]
        numbers[rows, len(path) - 1] = len(labels)
        column = len(path) - 1
        y_before = change.before[[row for row in rows if change.seen_before[row]] or rows, column].mean()
        y_after = change.after[[row for row in rows if change.seen_after[row]] or rows, column].mean()
        labels.append((path, len(path), y_before, y_after, before.get(path, 0), after.get(path, 0)))
    return labels, numbers


def futures_and_labels(widths_in_ems):
    changes = all_changes()
    rows_of_a_step = DEPTH + 2
    futures = np.zeros((len(POEM) * rows_of_a_step, WIDTH_OF_FUTURES, 4), dtype=np.uint8)
    all_labels = []
    for step, change in enumerate(changes):
        labels, numbers = labels_of_change(step, change)
        all_labels.append(labels)
        n, first = len(change.paths), step * rows_of_a_step
        futures[first, :n] = np.stack([change.shades * 255, change.seen_before * 255, change.seen_after * 255, np.full(n, 255)], axis=-1)
        for column in range(DEPTH):
            futures[first + 1 + column, :n, :2] = two_bytes(change.before[:, column])
            futures[first + 1 + column, :n, 2:] = two_bytes(change.after[:, column])
        futures[first + 1 + DEPTH, :n] = numbers
    most = max(map(len, all_labels))
    assert most < UNLABELED
    table = np.zeros((len(POEM), most * 3, 4), dtype=np.uint8)
    for step, labels in enumerate(all_labels):
        for i, (path, column, y_before, y_after, size_before, size_after) in enumerate(labels):
            table[step, 3 * i, :2], table[step, 3 * i, 2:] = two_bytes(np.array(y_before)), two_bytes(np.array(y_after))
            table[step, 3 * i + 1] = (size_before * 255, size_after * 255, round(widths_in_ems[path[-1]] * 40), VOCABULARY.index(path[-1]))
            table[step, 3 * i + 2] = (column, 0, 0, 255)
    print(f"{max(len(change.paths) for change in changes)} threads and {most} labels at most, {len(VOCABULARY)} words")
    return futures, table


def distances_to_edge(ink):
    reach = int(REACH_OF_DISTANCE * SUPERSAMPLING)
    nearest = {True: np.full(ink.shape, np.inf), False: np.full(ink.shape, np.inf)}
    padded = np.pad(ink, reach)
    for dy in range(-reach, reach + 1):
        for dx in range(-reach, reach + 1):
            moved = padded[reach + dy:reach + dy + ink.shape[0], reach + dx:reach + dx + ink.shape[1]]
            for side in (True, False):
                np.minimum(nearest[side], np.where(moved == side, np.hypot(dx, dy), np.inf), out=nearest[side])
    return (np.minimum(nearest[False], reach) - np.minimum(nearest[True], reach)) / SUPERSAMPLING


def words_and_widths(font_file):
    font = ImageFont.truetype(font_file, EM * SUPERSAMPLING)
    rows = -(-len(VOCABULARY) // (CELLS_ACROSS * 4))
    sheet = np.zeros((rows * CELL[1], CELLS_ACROSS * CELL[0], 4), dtype=np.uint8)
    widths = {}
    for i, word in enumerate(VOCABULARY):
        picture = Image.new("L", (CELL[0] * SUPERSAMPLING, CELL[1] * SUPERSAMPLING))
        baseline = (CELL[0] * SUPERSAMPLING // 2, round(CELL[1] * SUPERSAMPLING * 0.66))
        ImageDraw.Draw(picture).text(baseline, word, font=font, fill=255, anchor="ms")
        left, _, right, _ = picture.getbbox()
        widths[word] = (right - left) / (EM * SUPERSAMPLING)
        distance = distances_to_edge(np.array(picture) > 127)
        small = distance.reshape(CELL[1], SUPERSAMPLING, CELL[0], SUPERSAMPLING).mean((1, 3))
        cell, channel = i // 4, i % 4
        y, x = cell // CELLS_ACROSS * CELL[1], cell % CELLS_ACROSS * CELL[0]
        sheet[y:y + CELL[1], x:x + CELL[0], channel] = np.round((small / REACH_OF_DISTANCE * 0.5 + 0.5).clip(0, 1) * 255)
    return sheet, widths


parser = argparse.ArgumentParser(description="Computes the pictures of the scene next-word.")
parser.add_argument("font", help="GoudyBookletter1911.otf")
parser.add_argument("directory", type=pathlib.Path)
args = parser.parse_args()

words, widths = words_and_widths(args.font)
futures, labels = futures_and_labels(widths)
threads = attention_threads()
attention = np.dstack([threads, np.full(threads.shape[:2], 255, dtype=np.uint8)])
for name, table in {"words": words, "futures": futures, "labels": labels, "attention": attention}.items():
    Image.fromarray(table[::-1]).save(args.directory / f"{name}.png", optimize=True)
    print(name, table.shape)
