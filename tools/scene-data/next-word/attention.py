import numpy as np

from poem import ARTICLES, CLAUSE_TOKENS, POEM

THREADS_OF_A_HEAD = 36
PUNCTUATION = (",", ".")


def token_at(position):
    return POEM[position % len(POEM)]


def previous_token(position):
    return {1: 0.76, 2: 0.16, 3: 0.08}


def nearby_tokens(position):
    weights = np.exp(-np.arange(6) / 2.2)
    return {distance + 1: weight for distance, weight in enumerate(weights)}


def place_in_clause(position):
    return position % CLAUSE_TOKENS


def induction(position):
    copies_the_last_object = token_at(position) in ARTICLES and place_in_clause(position) == 0
    if copies_the_last_object:
        return {2: 0.86, 8: 0.09, 14: 0.05}
    return {CLAUSE_TOKENS - 1: 0.70, 2 * CLAUSE_TOKENS - 1: 0.30}


def punctuation(position):
    distances = [distance for distance in range(1, 3 * CLAUSE_TOKENS) if token_at(position - distance) in PUNCTUATION]
    return {distance: 0.55 ** i for i, distance in enumerate(distances)}


def far_nouns(position):
    distances = [distance for distance in range(3, 3 * CLAUSE_TOKENS) if place_in_clause(position - distance) in (1, 4)]
    return {distance: 0.8 ** i for i, distance in enumerate(distances)}


HEADS_FROM_EARLY_TO_LATE_LAYERS = [previous_token, nearby_tokens, punctuation, induction, far_nouns]


def threads_of_head(weights, random):
    shares = np.array(list(weights.values())) / sum(weights.values())
    ends = np.floor(np.cumsum(shares) * THREADS_OF_A_HEAD + random.random()).clip(0, THREADS_OF_A_HEAD).astype(int)
    ends[-1] = THREADS_OF_A_HEAD
    return np.repeat(list(weights), np.diff(ends, prepend=0))


def attention_threads():
    random = np.random.default_rng(7)
    rows = []
    for position in range(len(POEM)):
        threads = []
        for order, head in enumerate(HEADS_FROM_EARLY_TO_LATE_LAYERS):
            distances = threads_of_head(head(position), random)
            threads += [(distance, order, random.integers(256)) for distance in distances]
        rows.append(threads)
    return np.array(rows, dtype=np.uint8)
