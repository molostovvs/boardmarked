from collections import Counter, defaultdict
from dataclasses import dataclass
from functools import lru_cache
from itertools import count, takewhile

import numpy as np

from poem import POEM, next_token_shares, number_from

THREADS = 600
DEPTH = 12
CONTEXT = 12
ROOM_OF_A_THREAD = 0.022
ROOM_THAT_FILLS_HALF = 9.0
TOKENS_OF_THE_SAME_TONE = 4
THREADS_OF_A_FULL_GAP = 24
numbers = count()


@dataclass(eq=False)
class Thread:
    path: tuple
    order: float
    shade: float
    number: int


@lru_cache(maxsize=None)
def shares_after(context):
    return next_token_shares(list(context))


@lru_cache(maxsize=None)
def places_of_children(context):
    ranked = sorted(shares_after(context), key=lambda token: -shares_after(context)[token])
    side = 1 if len(" ".join(context)) % 2 else -1
    return {token: side * (rank + 1) // 2 * (1 if rank % 2 else -1) for rank, token in enumerate(ranked)}


def written_before(step):
    return tuple(POEM[i % len(POEM)] for i in range(step - CONTEXT + 1, step + 1))


def whole_shares(shares, total, random):
    tokens = list(shares)
    ends = np.cumsum([shares[token] for token in tokens]) * total + random.random()
    ends[-1] = max(ends[-1], total)
    counts = np.diff(np.minimum(np.floor(ends), total).astype(int), prepend=0)
    return dict(zip(tokens, counts))


def grown(context, threads, total, depth, random):
    if depth == 0:
        return threads + [Thread((), random.random(), random.random(), next(numbers)) for _ in range(total - len(threads))]
    children = defaultdict(list)
    undecided = [thread for thread in threads if not thread.path]
    for thread in threads:
        if thread.path:
            children[thread.path[0]].append(Thread(thread.path[1:], thread.order, thread.shade, thread.number))
    wanted = whole_shares(shares_after(context), total, random)
    for token in children:
        wanted[token] = max(wanted.get(token, 0), len(children[token]))
    while sum(wanted.values()) > total:
        wanted[max(wanted, key=lambda token: wanted[token] - len(children[token]))] -= 1
    if undecided:
        seats = [token for token in wanted for _ in range(wanted[token] - len(children[token]))]
        for thread, seat in zip(undecided, random.choice(len(seats), len(undecided), replace=False)):
            children[seats[seat]].append(thread)
    result = []
    for token, number in wanted.items():
        if number:
            for thread in grown((context + (token,))[-CONTEXT:], children[token], number, depth - 1, random):
                result.append(Thread((token,) + thread.path, thread.order, thread.shade, thread.number))
    return result


def sort_key(step, thread):
    context, key = written_before(step), []
    for token in thread.path:
        key.append(places_of_children(context)[token])
        context = (context + (token,))[-CONTEXT:]
    return (*key, thread.order)


def shared_tokens(a, b):
    return sum(1 for _ in takewhile(lambda pair: pair[0] == pair[1], zip(a, b)))


def heights(threads):
    n = len(threads)
    result = np.zeros((n, DEPTH))
    sizes = [Counter(thread.path[:column + 1] for thread in threads) for column in range(DEPTH)]
    gaps = np.full((n - 1, DEPTH), ROOM_OF_A_THREAD)
    for i, (above, below) in enumerate(zip(threads, threads[1:])):
        split = shared_tokens(above.path, below.path)
        for column in range(split, DEPTH):
            smaller = min(sizes[split][above.path[:split + 1]], sizes[split][below.path[:split + 1]])
            gaps[i, column] += (1 + 0.35 * (column - split)) * min(1.0, (smaller / THREADS_OF_A_FULL_GAP) ** 0.5)
    result[1:] = np.cumsum(gaps, axis=0)
    room = result[-1]
    centered = result / room - 0.5
    return 2 * centered * room / (room + ROOM_THAT_FILLS_HALF)


def all_states():
    states = [grown(written_before(0), [], THREADS, DEPTH, np.random.default_rng(1))]
    for step in range(1, len(POEM)):
        chosen = POEM[step]
        kept = [Thread(thread.path[1:], thread.order, thread.shade, thread.number) for thread in states[-1] if thread.path[0] == chosen]
        states.append(grown(written_before(step), kept, THREADS, DEPTH, np.random.default_rng(1 + step)))
    tones = {}
    for step, state in enumerate(states):
        state.sort(key=lambda thread: sort_key(step, thread))
        for thread in state:
            if thread.number not in tones:
                tones[thread.number] = 0.6 * number_from(" ".join(thread.path[:TOKENS_OF_THE_SAME_TONE])) + 0.4 * thread.shade
            thread.shade = tones[thread.number]
    return states


def numbers_that_stay(before, after, chosen):
    after_numbers = {thread.number: thread.number for thread in after}
    pairs = {thread.number: thread.number for thread in before if thread.path[0] == chosen and thread.number in after_numbers}
    free = defaultdict(list)
    for thread in after:
        if thread.number not in pairs:
            free[thread.path[:-1]].append(thread.number)
    for thread in before:
        if thread.path[0] == chosen and thread.number not in pairs and free[thread.path[1:]]:
            pairs[thread.number] = free[thread.path[1:]].pop()
    return pairs


@dataclass
class Change:
    paths: list
    before: np.ndarray
    after: np.ndarray
    seen_before: np.ndarray
    seen_after: np.ndarray
    shades: np.ndarray


def nearest(row, path, paths, rows):
    beside = [other for other in (max((r for r in rows if r < row), default=None), min((r for r in rows if r > row), default=None)) if other is not None]
    return max(beside, key=lambda other: shared_tokens(path, paths[other]))


def change_after(step, before, after):
    chosen = POEM[(step + 1) % len(POEM)]
    pairs = numbers_that_stay(before, after, chosen)
    heights_before = {thread.number: row for thread, row in zip(before, heights(before))}
    heights_after = {thread.number: np.concatenate(([0.0], row[:-1])) for thread, row in zip(after, heights(after))}
    taken = set(pairs.values())
    after_by_number = {thread.number: thread for thread in after}
    rows = [(thread.path, thread, thread.number, pairs.get(thread.number)) for thread in before]
    rows += [((chosen,) + thread.path[:-1], thread, None, thread.number) for thread in after if thread.number not in taken]
    def key(row):
        path, thread, _, new = row
        order = after_by_number[new].order if new is not None else thread.order
        return sort_key(step, Thread(path, order, 0, 0))
    rows.sort(key=key)
    paths = [row[0] for row in rows]
    n = len(rows)
    seen_before = np.array([row[2] is not None for row in rows])
    seen_after = np.array([row[3] is not None for row in rows])
    y_before, y_after = np.zeros((n, DEPTH)), np.zeros((n, DEPTH))
    for i, (_, _, old, new) in enumerate(rows):
        if old is not None:
            y_before[i] = heights_before[old]
        if new is not None:
            y_after[i] = heights_after[new]
    before_rows, after_rows = np.flatnonzero(seen_before), np.flatnonzero(seen_after)
    first, last = after_rows[0], after_rows[-1]
    for i in range(n):
        if not seen_before[i]:
            y_before[i] = y_before[nearest(i, paths[i], paths, before_rows)]
        if not seen_after[i]:
            if first < i < last:
                y_after[i] = y_after[nearest(i, paths[i], paths, after_rows)]
            else:
                edge, side = (first, -1) if i < first else (last, 1)
                y_after[i] = y_after[edge] + side * (0.10 + 0.45 * np.abs(y_before[i] - y_before[edge]))
    shades = np.array([(after_by_number[new] if new is not None else thread).shade for _, thread, _, new in rows])
    return Change(paths, y_before, y_after, seen_before, seen_after, shades)


def all_changes():
    states = all_states()
    return [change_after(step, state, states[(step + 1) % len(states)]) for step, state in enumerate(states)]
