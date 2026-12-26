#!/usr/bin/env python3
import pathlib, sys
import numpy as np
from PIL import Image
from scipy import ndimage
from scipy.interpolate import LinearNDInterpolator, NearestNDInterpolator
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components, dijkstra
from scipy.spatial import Delaunay

WIDTH, DEPTH, HIGHEST = 11.6, 3.4, 0.5
SEA = [[(-2.7, 3.9, .75), (-1.5, 2.9, .52), (-.75, 2.1, .30), (-.25, 1.45, .13)],
       [(-1.9, -.35, .60), (-1.15, .2, .27), (-.75, .5, .10)],
       [(5.9, 1.75, .32), (4.4, 1.5, .22), (3.3, 1.55, .24), (2.35, 1.3, .10)],
       [(-5.9, 2.3, .34), (-4.6, 2.05, .24), (-3.7, 1.95, .14)]]
ISLANDS = [(-1.95, 2.95, .20), (-1.35, 2.45, .10), (4.5, 1.55, .07), (-1.75, .1, .10)]
MOUNTAINS = [[(.75, 2.75, .5), (1.6, 2.25, 1.), (2.7, 2.35, .9), (4.1, 2.6, 1.), (5.8, 2.4, .8)],
             [(.75, .45, .55), (1.7, .72, .9), (3.0, .62, 1.), (4.4, .75, .9), (5.8, .8, .8)],
             [(-5.8, 1.1, .9), (-4.5, 1.3, 1.), (-3.3, 1.15, .95), (-2.4, .95, .75), (-1.7, 1.1, .4)],
             [(-5.8, 3.1, .8), (-4.2, 2.8, 1.), (-3.1, 2.65, .6)]]
GRIDS = [(256, 120, .02), (512, 60, .02), (1024, 40, .012), (2048, 14, .006)]
NEIGHBOURS = [(-1, -1), (-1, 0), (-1, 1), (0, -1), (0, 1), (1, -1), (1, 0), (1, 1)]
ERODIBILITY, AREA_EXPONENT, DIFFUSION = 4.0, .45, .0011
VERTICAL_SCALE, LEAST_AREA_OF_A_RIVER = .16, .05
TERRAIN_SIZE, SHORE_REACH = (1536, 450), .35
MOON, MOONLIGHT_SIZE = np.array([-.72, .38, .46]) / np.linalg.norm([-.72, .38, .46]), (768, 225)

ROOTS = [(-.35, 1.05), (3.0, 1.75), (-3.0, 1.8), (1.0, 1.5), (.6, .5), (1.2, 2.9), (-2.6, .5), (4.6, 1.9)]
COST_OF_CLIMB, COST_OF_STEEP_GROUND, COST_OF_HEIGHT = 10.0, 7.0, 6.0
TOWNS, TRAVELLERS_OF_A_TOWN = 190, 60
LEAST_TRAVELLERS, LARGEST_REACHED = 10, .9
TABLE_WIDTH, TEXELS_OF_A_RECORD, DISTANCE_SIZE = 1024, 3, (288, 84)


def noise(x, y, frequency, seed):
    angles = np.random.default_rng(seed).uniform(0, 2 * np.pi, (64 + int(DEPTH * frequency), 64 + int(WIDTH * frequency)))
    u, v = (x + WIDTH / 2) * frequency + 2, y * frequency + 2
    column, row = np.floor(u).astype(int), np.floor(v).astype(int)
    u, v = u - column, v - row

    def corner(right, up):
        angle = angles[row + up, column + right]
        return np.cos(angle) * (u - right) + np.sin(angle) * (v - up)
    su, sv = u**3 * (u * (u * 6 - 15) + 10), v**3 * (v * (v * 6 - 15) + 10)
    return (corner(0, 0) * (1 - su) + corner(1, 0) * su) * (1 - sv) + (corner(0, 1) * (1 - su) + corner(1, 1) * su) * sv


def octaves(x, y, frequency, seed, count, gain=.5):
    return sum(gain**i * noise(x, y, frequency * 2**i, seed + i) for i in range(count))


def grid(columns, rows):
    return np.meshgrid((np.arange(columns) + .5) / columns * WIDTH - WIDTH / 2, (np.arange(rows) + .5) / rows * DEPTH)


def along(x, y, line):
    for (ax, ay, start), (bx, by, end) in zip(line, line[1:]):
        t = np.clip(((x - ax) * (bx - ax) + (y - ay) * (by - ay)) / ((bx - ax)**2 + (by - ay)**2), 0, 1)
        yield np.hypot(x - ax - t * (bx - ax), y - ay - t * (by - ay)), start + t * (end - start)


def distance_from_sea(x, y):
    u, v = x + .16 * octaves(x, y, 1.3, 90, 4), y + .16 * octaves(x, y, 1.3, 95, 4)
    land = np.min([distance - radius for line in SEA for distance, radius in along(u, v, line)], axis=0)
    for island_x, island_y, radius in ISLANDS:
        land = np.maximum(land, radius - np.hypot(u - island_x, v - island_y))
    return land + .10 * octaves(x, y, 2.6, 5, 5, .55)


def uplift(x, y, land):
    u, v = x + .45 * octaves(x, y, .9, 70, 3), y + .45 * octaves(x, y, .9, 75, 3)
    ranges = sum(np.max([strength * np.exp(-(distance / .36)**2) for distance, strength in along(u, v, line)], axis=0) for line in MOUNTAINS)
    ranges = ranges * (.75 + .7 * octaves(x, y, 1.6, 40, 3))
    hills = np.clip(.42 + 1.5 * octaves(x, y, 1.25, 60, 3), 0, 1.2)**1.3
    return (.10 + .95 * hills + 1.1 * np.clip(ranges, 0, 2)) * np.clip(land / .22, .06, 1)


def steepest_descent(height, sea):
    rows, columns = height.shape
    around = np.pad(height, 1, constant_values=1e9)
    own = np.arange(height.size).reshape(height.shape)
    receiver, steepest, length = own.copy(), np.zeros_like(height), np.ones_like(height)
    for up, right in NEIGHBOURS:
        step = np.hypot(up, right)
        slope = (height - around[1 + up:rows + 1 + up, 1 + right:columns + 1 + right]) / step
        steeper = slope > steepest
        steepest[steeper], receiver[steeper], length[steeper] = slope[steeper], (own + up * columns + right)[steeper], step
    receiver[sea] = own[sea]
    return receiver.ravel(), length.ravel()


def cells_by_steps_to_the_mouth(receiver):
    steps, jump = (receiver != np.arange(receiver.size)).astype(np.int64), receiver.copy()
    while True:
        further = steps + steps[jump]
        if (further == steps).all():
            break
        steps, jump = further, jump[jump]
    return np.split(np.argsort(steps, kind="stable"), np.cumsum(np.bincount(steps))[:-1])


def without_pits(height, sea):
    for _ in range(6):
        lowest_around = ndimage.minimum_filter(height, footprint=[[1, 1, 1], [1, 0, 1], [1, 1, 1]], mode="nearest")
        pit = (height <= lowest_around) & ~sea
        height = np.where(pit, lowest_around + 1e-5, height)
    return height


def erode(height, sea, rise, cell, steps, seconds):
    for _ in range(steps):
        height = without_pits(np.where(sea, 0, height + rise * seconds), sea)
        receiver, length = steepest_descent(height, sea)
        levels = cells_by_steps_to_the_mouth(receiver)
        area = np.full(height.size, cell * cell)
        for level in reversed(levels[1:]):
            np.add.at(area, receiver[level], area[level])
        cut = ERODIBILITY * seconds * area**AREA_EXPONENT / (length * cell)
        flat = height.ravel().copy()
        for level in levels[1:]:
            flat[level] = (flat[level] + cut[level] * flat[receiver[level]]) / (1 + cut[level])
        height = flat.reshape(height.shape)
        creep = DIFFUSION * seconds / cell**2
        rounds = int(np.ceil(creep / .2))
        for _ in range(rounds):
            height = np.where(sea, 0, height + creep / rounds * ndimage.laplace(height, mode="nearest"))
    return height, area.reshape(height.shape)


def resized(values, columns, rows):
    return ndimage.zoom(values, (rows / values.shape[0], columns / values.shape[1]), order=1, mode="nearest", grid_mode=True)


def with_valley_floors(height, area, sea, cell):
    river = (area > LEAST_AREA_OF_A_RIVER) | sea
    away, (row, column) = ndimage.distance_transform_edt(~river, return_indices=True)
    floor, water = height[row, column], np.where(sea, LEAST_AREA_OF_A_RIVER, area)[row, column]
    width = .018 + .010 * np.log2(np.clip(water / LEAST_AREA_OF_A_RIVER, 1, 32))
    side = np.clip((away * cell - .35 * width) / (1.6 * width), 0, 1)
    height = np.where(sea, 0, floor + (height - floor) * side * side * (3 - 2 * side))
    return np.where(sea, 0, ndimage.gaussian_filter(height, .8))


def make_land():
    height = None
    for columns, steps, seconds in GRIDS:
        rows = columns * 600 // 2048
        x, y = grid(columns, rows)
        land = distance_from_sea(x, y)
        sea = land < 0
        height = .02 * np.random.default_rng(1).random(x.shape) if height is None else resized(height, columns, rows)
        height, area = erode(np.where(sea, 0, height), sea, uplift(x, y, land), WIDTH / columns, steps, seconds)
    return with_valley_floors(height, area, sea, WIDTH / columns) * VERTICAL_SCALE, land


def sample(values, places):
    rows, columns = values.shape
    x, y = places.T
    return ndimage.map_coordinates(values, [y / DEPTH * rows - .5, (x + WIDTH / 2) / WIDTH * columns - .5], order=1, mode="nearest")


def two_bytes(share, dropped_bits=0):
    number = np.clip(np.round(share * 65535), 0, 65535).astype(np.int64) >> dropped_bits << dropped_bits
    return number >> 8, number & 255


def place_bytes(places):
    return [*two_bytes(places[:, 0] / WIDTH + .5), *two_bytes(places[:, 1] / DEPTH)]


def spacing(y):
    return .030 + .006 * y


def scattered_places(random, land):
    rows, y = [], -.02
    while y < DEPTH:
        step = spacing(y)
        x = -WIDTH / 2 + (np.arange(int(WIDTH / step) + 2) + .5 * (len(rows) % 2)) * step
        rows.append(np.stack([x, np.full(len(x), y)], 1) + random.uniform(-.30, .30, (len(x), 2)) * step)
        y += .87 * step
    places = np.concatenate(rows)
    inside = (np.abs(places[:, 0]) < WIDTH / 2) & (places[:, 1] > 0) & (places[:, 1] < DEPTH)
    places = places[inside]
    return places[sample(land, places) > 0]


def steepness(height):
    rise_y, rise_x = np.gradient(height, DEPTH / height.shape[0], WIDTH / height.shape[1])
    return ndimage.gaussian_filter(np.hypot(rise_x, rise_y), 1.5)


def road_map(places, height, land, steep):
    PARTS = 5
    corners = Delaunay(places).simplices
    edges = np.unique(np.sort(np.concatenate([corners[:, [0, 1]], corners[:, [1, 2]], corners[:, [0, 2]]]), 1), axis=0)
    start, end = places[edges[:, 0]], places[edges[:, 1]]
    length = np.hypot(*(start - end).T)
    passable = length < 3.2 * spacing(start[:, 1])
    cost, before = np.zeros(len(edges)), sample(height, start)
    for part in range(1, PARTS + 1):
        here = start + (end - start) * part / PARTS
        now = sample(height, here)
        passable &= sample(land, here) > 0
        climb = np.abs(now - before) / (length / PARTS)
        cost += length / PARTS * (1 + COST_OF_CLIMB * climb + COST_OF_STEEP_GROUND * sample(steep, here) + COST_OF_HEIGHT * now)
        before = now
    roads = coo_matrix((cost[passable], edges[passable].T), (len(places), len(places))).tocsr()
    return roads + roads.T


def travellers_through(order, parent, living):
    passing = living.copy()
    for place in order[:0:-1]:
        passing[parent[place]] += passing[place]
    return passing


def choose_towns(random, places, roots, connected, usual_travellers, steep):
    score = usual_travellers - 4.8 * sample(steep, places) + random.uniform(0, 1.5, len(places))
    gap = (.11 + .03 * places[:, 1]) * random.choice([1, 1.7, 2.4], len(places), p=[.25, .45, .3])
    towns = list(roots)
    for place in connected[np.argsort(-score[connected])]:
        if len(towns) == TOWNS:
            break
        if (np.hypot(*(places[towns] - places[place]).T) > gap[place]).all():
            towns.append(place)
    size = np.clip((score[towns] - 2) / 7, 0, 1) * random.uniform(0, 1, len(towns))**1.3
    size[:len(roots)] = 1
    return np.array(towns), size


def records_of_tree(places, order, distance, parent, passing):
    kept = order[passing[order] >= LEAST_TRAVELLERS]
    kept = kept[np.argsort(-passing[kept], kind="stable")]
    rank = np.zeros(len(places), int)
    rank[kept] = np.arange(len(kept))
    toward_root = rank[parent[kept]]
    busiest_child = np.arange(len(kept))
    for record in range(len(kept) - 1, 0, -1):
        busiest_child[toward_root[record]] = record
    is_leaf = busiest_child == np.arange(len(kept))
    is_busiest = busiest_child[toward_root] == np.arange(len(kept))
    line = places[kept].copy()
    for _ in range(2):
        line[1:] = (.25 * line[toward_root] + .5 * line + .25 * line[busiest_child])[1:]
    travellers = np.clip(np.round(np.log2(passing[kept]) * 16), 0, 255)
    opaque = np.full(len(kept), 255)
    texels = [place_bytes(line), [toward_root >> 8, toward_root & 255, *two_bytes(distance[kept])], [travellers, is_busiest * 255, is_leaf * 255, opaque]]
    return np.stack([np.stack(texel, 1) for texel in texels], 1).reshape(-1, 4).astype("u1")


def distance_map(places, distance, connected, land):
    x, y = grid(*DISTANCE_SIZE)
    known = places[connected], distance[connected]
    between, nearest = LinearNDInterpolator(*known)(x, y), NearestNDInterpolator(*known)(x, y)
    on_land = resized(land, *DISTANCE_SIZE) > 0
    smooth = ndimage.gaussian_filter(np.where(on_land & ~np.isnan(between), between, nearest), .6)
    parts, _ = ndimage.label(land > 0)
    main = np.bincount(parts[parts > 0]).argmax()
    out_of_reach = ndimage.binary_dilation(resized(((parts > 0) & (parts != main)).astype(float), *DISTANCE_SIZE) > 0, iterations=1)
    near_main = ndimage.binary_dilation(resized((parts == main).astype(float), *DISTANCE_SIZE) > 0, iterations=1)
    return np.where(out_of_reach & ~near_main, 1.0, smooth * LARGEST_REACHED)


def rows_of_table(texels, rows):
    block = np.zeros((rows * TABLE_WIDTH, 4), "u1")
    block[:len(texels)] = texels
    return block.reshape(rows, TABLE_WIDTH, 4)


def save(path, bottom_row_first):
    Image.fromarray(bottom_row_first[::-1].astype("u1")).save(path, optimize=True)


def save_terrain(path, height, land):
    columns, rows = TERRAIN_SIZE
    fine_land = resized(land, columns, rows) > 0
    shore = (ndimage.distance_transform_edt(fine_land) - ndimage.distance_transform_edt(~fine_land)) * WIDTH / columns
    shore = np.clip(np.round(127.5 + 127.5 * ndimage.gaussian_filter(shore, .7) / SHORE_REACH), 0, 255)
    save(path, np.stack([*two_bytes(resized(height, columns, rows) / HIGHEST, dropped_bits=2), shore], 2))


def moonlight_past_the_hills(height, places, ground):
    light = np.ones(len(places))
    for way in .012 * np.arange(1, 61):
        above = ground + MOON[2] * way + .003 - sample(height, places + MOON[:2] * way)
        light = np.minimum(light, .5 + above / (.05 * way + .004))
    return np.maximum(light, 0)


def open_sky(height, places, ground):
    LOOKS_AROUND, GOLDEN_ANGLE = 48, 2.39996
    open_share = np.zeros(len(places))
    for look in range(LOOKS_AROUND):
        angle, away = GOLDEN_ANGLE * look, .012 + .22 * look / LOOKS_AROUND
        rise = sample(height, places + away * np.array([np.cos(angle), np.sin(angle)])) - ground
        open_share += np.clip(1 - 1.6 * rise / away, 0, 1) / LOOKS_AROUND
    return open_share


def save_moonlight(path, height):
    columns, rows = MOONLIGHT_SIZE
    places = np.stack([axis.ravel() for axis in grid(columns, rows)], 1)
    ground = sample(height, places)
    light, sky = moonlight_past_the_hills(height, places, ground), open_sky(height, places, ground)
    save(path, np.round(255 * np.stack([light, sky, np.zeros_like(sky)], 1)).reshape(rows, columns, 3))


def main():
    scene = pathlib.Path(sys.argv[1])
    height, land = make_land()
    save_terrain(scene / "terrain.png", height, land)
    save_moonlight(scene / "moonlight.png", height)

    random = np.random.default_rng(7)
    places, steep = scattered_places(random, land), steepness(height)
    roads = road_map(places, height, land, steep)
    part = connected_components(roads)[1]
    connected = np.flatnonzero(part == np.bincount(part).argmax())
    roots = [connected[np.argmin(np.hypot(*(places[connected] - root).T))] for root in ROOTS]
    distances, parents = dijkstra(roads, indices=roots, return_predecessors=True)
    orders = [connected[np.argsort(distance[connected])] for distance in distances]
    everybody_alike = np.ones(len(places))
    usual_travellers = np.mean([np.log2(travellers_through(*tree, everybody_alike)) for tree in zip(orders, parents)], axis=0)
    towns, sizes = choose_towns(random, places, roots, connected, usual_travellers, steep)
    living = everybody_alike.copy()
    living[towns] += TRAVELLERS_OF_A_TOWN

    trees, maps = [], []
    for root, order, distance, parent in zip(roots, orders, distances, parents):
        share = distance / distance[order[-1]]
        passing = travellers_through(order, parent, living)
        parent[root] = root
        trees.append(records_of_tree(places, order, share, parent, passing))
        maps.append(distance_map(places, share, connected, land))

    rows = -(-max(map(len, trees)) // TABLE_WIDTH)
    size_bytes = np.round(sizes * 255)
    town_places = np.stack(place_bytes(places[towns]), 1)
    town_sizes = np.stack([size_bytes, size_bytes, size_bytes, np.full(TOWNS, 255)], 1)
    save(scene / "roads.png", np.concatenate([rows_of_table(tree, rows) for tree in trees] + [rows_of_table(np.concatenate([town_places, town_sizes]), 1)]))
    pairs = [np.stack([*two_bytes(a, dropped_bits=3), *two_bytes(b, dropped_bits=3)], 2) for a, b in zip(maps[::2], maps[1::2])]
    save(scene / "distances.png", np.concatenate(pairs))
    counts = [len(tree) // TEXELS_OF_A_RECORD for tree in trees]
    (scene / "table.glsl").write_text(
        f"const int TABLE_WIDTH = {TABLE_WIDTH}, ROWS_OF_A_TREE = {rows}, TOWNS = {TOWNS}, ROW_OF_TOWNS = {rows * len(trees)};\n"
        f"const int RECORDS[{len(trees)}] = int[]({', '.join(map(str, counts))});\n")
    print(f"{len(connected)} places, {counts} of them on a road that is drawn")


main()
