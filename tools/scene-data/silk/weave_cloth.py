#!/usr/bin/env python3
import pathlib
import sys

import numpy as np
from PIL import Image

DOUBLINGS = (4, 5, 6)
CLOTHS_IN_A_LOOP = 6
REST_SHARE = 0.09
UNDER, STRAIGHT, OVER = 0, 1, 2
IN_A_SHEET_THAT_TURNS_OVER = 4
COLUMNS_FOR_THREADS = sum(1 << d for d in DOUBLINGS)
COLUMNS = COLUMNS_FOR_THREADS + 2 * len(DOUBLINGS)
LARGEST_16_BIT = 65535


def layers(doublings):
    for merge in range(1, doublings + 1):
        for step in range(merge):
            yield 1 << (merge - step), step == 0


def partner(wire, block, mirrors):
    in_block = wire % block
    return wire - in_block + block - 1 - in_block if mirrors else wire ^ (block // 2)


def sorting_network(threads, key, doublings):
    rows = []
    for block, mirrors in layers(doublings):
        after = threads.copy()
        for upper in range(len(threads)):
            lower = partner(upper, block, mirrors)
            if upper < lower and key[threads[upper]] > key[threads[lower]]:
                after[upper], after[lower] = threads[lower], threads[upper]
        rows.append((threads, after, mirrors))
        threads = after
    assert (np.diff(key[threads]) > 0).all()
    return rows + [(threads, threads, False)], threads


def endless_cloth(doublings):
    count = 1 << doublings
    random = np.random.default_rng(doublings)
    color = np.arange(count)
    tags = [random.permutation(count) for _ in range(CLOTHS_IN_A_LOOP)]
    first = threads = np.argsort(tags[-1])
    rows = []
    for tag in tags:
        for key in (color, tag):
            more, threads = sorting_network(threads, key, doublings)
            rows += more
    assert (threads == first).all()
    return rows


def in_order_of_drawing(before, after, mirrors):
    wires = np.arange(len(before))
    goes_to = np.argsort(after)[before]
    moves = goes_to - wires
    side = np.where(moves > 0, OVER, np.where(moves < 0, UNDER, STRAIGHT))
    nearer = np.where(moves < 0, -wires, wires)
    order = np.lexsort((nearer, moves, side))
    return np.stack([before, wires, goes_to, side + IN_A_SHEET_THAT_TURNS_OVER * mirrors], 1)[order]


def length_of(block):
    return 0.45 + 0.36 * block**0.6


def ends_of_rows(doublings):
    lengths = [length_of(block) for block, _ in layers(doublings)]
    lengths.append(sum(lengths) * REST_SHARE / (1 - REST_SHARE))
    ends = np.concatenate([[0], np.cumsum(lengths)]) / sum(lengths)
    return np.round(ends * LARGEST_16_BIT).astype(int)


height = 2 * CLOTHS_IN_A_LOOP * (sum(1 for _ in layers(max(DOUBLINGS))) + 1)
table = np.zeros((height, COLUMNS, 4), np.uint8)
column = 0
for number, doublings in enumerate(DOUBLINGS):
    count = 1 << doublings
    for y, row in enumerate(endless_cloth(doublings)):
        table[y, column:column + count] = in_order_of_drawing(*row)
    column += count
    ends = ends_of_rows(doublings)
    for y, (start, end) in enumerate(zip(ends, ends[1:])):
        table[y, COLUMNS_FOR_THREADS + number] = start >> 8, start & 255, end >> 8, end & 255
    for y in range(height):
        table[y, COLUMNS_FOR_THREADS + len(DOUBLINGS) + number, 0] = np.searchsorted(ends, y * LARGEST_16_BIT / height, side="right") - 1
Image.fromarray(table[::-1]).save(pathlib.Path(sys.argv[1]) / "threads.png", optimize=True)
