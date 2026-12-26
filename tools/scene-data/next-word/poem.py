CLAUSES = """
river carries stone
stone remembers fire
fire follows wind
wind wakes forest
forest drinks rain
rain finds sea
sea mirrors moon
moon leads night
night hides road
road crosses mountain
mountain keeps snow
snow covers field
field calls bird
bird carries seed
seed becomes tree
tree shades spring
spring feeds river
"""

VERBS = {
    "river": "carries follows finds crosses remembers feeds leaves wakes",
    "stone": "remembers keeps breaks becomes hides holds",
    "fire": "follows becomes wakes eats fears leaves finds paints",
    "wind": "wakes carries follows moves crosses calls bends finds",
    "forest": "drinks hides keeps remembers covers feeds shades",
    "rain": "finds feeds wakes becomes covers fills follows leaves",
    "sea": "mirrors keeps carries becomes remembers takes follows holds",
    "moon": "leads follows moves mirrors wakes paints finds crosses",
    "night": "hides covers brings keeps follows holds cools leaves",
    "road": "crosses follows finds leaves remembers climbs meets",
    "mountain": "keeps holds feeds hides becomes remembers shades",
    "snow": "covers hides becomes feeds paints cools follows fills",
    "field": "calls feeds keeps drinks holds remembers covers",
    "bird": "carries follows finds leaves crosses wakes calls remembers",
    "seed": "becomes follows finds keeps breaks drinks remembers",
    "tree": "shades holds feeds drinks remembers bends becomes keeps",
    "spring": "feeds becomes wakes finds fills leaves calls brings",
}
VERBS_OF_OTHER_NOUNS = "finds follows keeps covers remembers leaves holds becomes"

OBJECTS = {
    "river": "stone sea boat bridge field forest moon mountain rain",
    "stone": "fire mountain river road wall sand night snow",
    "fire": "wind forest night star ash stone sun field",
    "wind": "forest sea bird cloud leaf sand seed snow",
    "forest": "rain bird river leaf snow fire light night",
    "rain": "sea river field leaf stone spring cloud mountain",
    "sea": "moon sand river boat sun cloud stone night",
    "moon": "night sea sun snow star bird river road",
    "night": "road star moon city fire bird sea light",
    "road": "mountain city river bridge field forest sea night",
    "mountain": "snow river cloud stone sun spring forest road",
    "snow": "field mountain road forest river night wall leaf",
    "field": "bird rain sun seed river wind snow road",
    "bird": "seed wind sea forest sun cloud tree leaf",
    "seed": "tree field wind leaf sun rain bird stone",
    "tree": "spring bird river leaf road light wind seed",
    "spring": "river leaf field sea bird forest seed stone",
}
OBJECTS_OF_OTHER_NOUNS = "river sea night wind road light field moon"

CLAUSE_TOKENS = 6
ENDS = [",", ",", ",", "."]
ARTICLES = ("the", "a", "every")
CONJUNCTIONS = ("and", "while")


def poem_tokens():
    clauses = [line.split() for line in CLAUSES.split("\n") if line]
    assert all(clause[2] == following[0] for clause, following in zip(clauses, clauses[1:] + clauses[:1]))
    return [token for i, (subject, verb, thing) in enumerate(clauses)
            for token in ("the", subject, verb, "the", thing, "." if i == len(clauses) - 1 else ENDS[i % len(ENDS)])]


POEM = poem_tokens()
VERB_WORDS = {verb for verbs in [*VERBS.values(), VERBS_OF_OTHER_NOUNS] for verb in verbs.split()}
VOCABULARY = sorted({*POEM, *VERB_WORDS, *ARTICLES, *CONJUNCTIONS, *OBJECTS_OF_OTHER_NOUNS.split()}
                    | {noun for nouns in OBJECTS.values() for noun in nouns.split()})


def number_from(text):
    value = 2166136261
    for byte in text.encode():
        value = (value ^ byte) * 16777619 % 2**32
    value = (value ^ value >> 15) * 2246822519 % 2**32
    return (value ^ value >> 13) / 2**32


def falling_shares(words, seed, whole, slope):
    ranked = sorted(words.split(), key=lambda word: number_from(f"{word} after {seed}"))
    weights = [1 / (rank + 1.5) ** slope for rank in range(len(ranked))]
    return {word: whole * weight / sum(weights) for word, weight in zip(ranked, weights)}


def without(words, word):
    return " ".join(other for other in words.split() if other != word)


def next_token_shares(context):
    clause = []
    for token in reversed(context):
        if token in (",", ".") or token in CONJUNCTIONS:
            break
        clause.insert(0, token)
    if not clause:
        return {"the": 0.93, "a": 0.07} if context[-1] in CONJUNCTIONS else {"the": 0.88, "and": 0.07, "a": 0.05}
    verbs = [token for token in clause if token in VERB_WORDS]
    last = clause[-1]
    if last in ARTICLES and not verbs:
        copied = next(token for token in reversed(context[:-1]) if token not in (",", ".", *CONJUNCTIONS))
        return {copied: 0.86} | falling_shares(without(OBJECTS.get(copied, OBJECTS_OF_OTHER_NOUNS), copied), copied, 0.14, 1.0)
    if last in ARTICLES:
        return falling_shares(without(OBJECTS.get(clause[1], OBJECTS_OF_OTHER_NOUNS), clause[1]), clause[1], 1.0, 0.9)
    if last in VERB_WORDS:
        return {"the": 0.86, "a": 0.09, "every": 0.05}
    if not verbs:
        return falling_shares(VERBS.get(last, VERBS_OF_OTHER_NOUNS), last, 1.0, 1.0)
    return {",": 0.74, ".": 0.17, "and": 0.06, "while": 0.03}
