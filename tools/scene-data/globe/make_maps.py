import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter, gaussian_filter1d, map_coordinates, maximum_filter, minimum_filter
from scipy.spatial import cKDTree

SOUTH, NORTH = -24.0, 86.0
EARTH_WIDTH, LIGHTS_WIDTH, GLOW_WIDTH = 2048, 5760, 720
STRIPS, COLUMNS_BESIDE_A_STRIP, STEPS_OF_LIGHT = 4, 8, 16
COAST_REACH_DEGREES = 3.0
SMALLEST_ISLAND, SMALLEST_LAKE = 0.22, 1.0
BRIGHTEST_GLOW = 0.6
WEATHER_FOR_THE_POLE = (-165.0, 42.0)

Image.MAX_IMAGE_PIXELS = None


def height_of(width):
    return round(width * (NORTH - SOUTH) / 360)


def cut_out(world, width, method=Image.LANCZOS):
    rows = world.shape[0]
    box = (0, (90 - NORTH) / 180 * rows, world.shape[1], (90 - SOUTH) / 180 * rows)
    return np.asarray(Image.fromarray(world.astype(np.float32)).resize((width, height_of(width)), method, box=box))


def ramp(x, low, high):
    t = np.clip((x - low) / (high - low), 0, 1)
    return t * t * (3 - 2 * t)


def read_night(path):
    legend_rows = 360
    red, green, blue = np.asarray(Image.open(path).convert("RGB"))[:-legend_rows].astype(np.float32).transpose(2, 0, 1)
    yellow = np.minimum(red, green) - 0.52 * blue
    lights = np.clip((yellow - 6) / 117, 0, 1)
    far_from_lights = (maximum_filter(yellow, 13) < 7).astype(np.float32)
    around = gaussian_filter(blue * far_from_lights, 14) / (gaussian_filter(far_from_lights, 14) + 1e-3)
    trust = gaussian_filter(far_from_lights, 9) ** 2 * far_from_lights
    return lights, blue * trust + around * (1 - trust)


def rings(path):
    for feature in json.loads(path.read_text())["features"]:
        shape = feature["geometry"]
        polygons = [shape["coordinates"]] if shape["type"] == "Polygon" else shape["coordinates"]
        for polygon in polygons:
            yield feature["properties"], [np.array(ring, float)[:, :2] for ring in polygon]


def square_degrees(ring):
    x, y = ring.T
    return abs(np.sum(x[:-1] * y[1:] - x[1:] * y[:-1])) / 2 * np.cos(np.radians(y.mean()))


def points_along(ring, step=0.05):
    for a, b in zip(ring[:-1], ring[1:]):
        edge_of_the_map = abs(a[0]) > 179.98 and abs(b[0]) > 179.98
        if edge_of_the_map or a[1] < -89:
            continue
        count = max(1, int(np.ceil(np.abs(b - a).max() / step)))
        yield a + (b - a) * (np.arange(count) / count)[:, None]


def on_sphere(longitude, latitude):
    longitude, latitude = np.radians(longitude), np.radians(latitude)
    return np.stack([np.cos(latitude) * np.cos(longitude), np.cos(latitude) * np.sin(longitude), np.sin(latitude)], -1)


def distance_to_coast(land_path, lakes_path):
    width, height = 8192, 4096
    mask = Image.new("L", (width, height), 0)
    pen, points = ImageDraw.Draw(mask), []

    def draw(ring, fill):
        pen.polygon([((x + 180) / 360 * width, (90 - y) / 180 * height) for x, y in ring], fill=fill)
        points.extend(points_along(ring))

    for _, (outline, *holes) in rings(land_path):
        if square_degrees(outline) < SMALLEST_ISLAND:
            continue
        draw(outline, 1)
        for hole in holes:
            draw(hole, 0)
    for properties, (outline, *_) in rings(lakes_path):
        if properties["scalerank"] <= 1 and square_degrees(outline) >= SMALLEST_LAKE:
            draw(outline, 0)

    rows = height_of(EARTH_WIDTH)
    longitude, latitude = np.meshgrid((np.arange(EARTH_WIDTH) + 0.5) / EARTH_WIDTH * 360 - 180,
                                      NORTH - (np.arange(rows) + 0.5) / rows * (NORTH - SOUTH))
    distance, _ = cKDTree(on_sphere(*np.concatenate(points).T)).query(on_sphere(longitude, latitude), workers=8)
    land = np.asarray(mask)[((90 - latitude) / 180 * height).astype(int), ((longitude + 180) / 360 * width).astype(int)]
    return np.where(land, 1, -1) * np.degrees(distance)


def without_edge_at_the_date_line(world, overlap):
    width = world.shape[1]
    fade = ramp(np.arange(overlap), 0, overlap - 1)
    ring = world[:, : width - overlap].copy()
    ring[:, :overlap] = world[:, width - overlap:] * (1 - fade) + world[:, :overlap] * fade
    three = Image.fromarray(np.concatenate([ring] * 3, 1).astype(np.float32)).resize((3 * width, world.shape[0]), Image.BICUBIC)
    return np.asarray(three)[:, width: 2 * width]


def with_weather_at_the_pole(world):
    rows, columns = world.shape
    cap_rows = round(rows * 34 / 180)
    latitude = 90 - (np.arange(cap_rows) + 0.5) / rows * 180
    longitudes, latitudes = np.meshgrid((np.arange(columns) + 0.5) / columns * 360 - 180, latitude)
    pole = on_sphere(*WEATHER_FOR_THE_POLE)
    east = np.cross([0, 0, 1], pole) / np.linalg.norm(np.cross([0, 0, 1], pole))
    x, y, z = np.moveaxis(on_sphere(longitudes, latitudes) @ np.array([east, np.cross(pole, east), pole]), -1, 0)
    place = [(90 - np.degrees(np.arcsin(np.clip(z, -1, 1)))) / 180 * rows - 0.5, (np.degrees(np.arctan2(y, x)) + 180) / 360 * columns - 0.5]
    result, share = world.copy(), ramp(latitude, 57, 66)[:, None]
    result[:cap_rows] = world[:cap_rows] * (1 - share) + map_coordinates(world, place, order=1, mode="grid-wrap") * share
    return result


def cover_of_clouds(weather_path, cold_path):
    white = np.asarray(Image.open(weather_path).convert("RGB")).min(2).astype(np.float32)
    warmth = np.asarray(Image.open(cold_path).convert("L")).astype(np.float32)
    latitude = 90 - (np.arange(white.shape[0])[:, None] + 0.5) / white.shape[0] * 180
    high = ramp(gaussian_filter(warmth, 1.0), 192, 112)
    smooth_light = gaussian_filter(minimum_filter(white, 25), 12)
    ground_and_sun_glint = np.clip(smooth_light, 20, 225 - 105 * gaussian_filter(high, 12))
    thick = ramp((white - ground_and_sun_glint) / (245 - ground_and_sun_glint), 0.26, 1.05)
    low_clouds = 0.16 + 0.24 * ramp(latitude, 0, 30)
    cover = without_edge_at_the_date_line(thick * (low_clouds + (1 - low_clouds) * high), 160)
    return with_weather_at_the_pole(np.clip(cover, 0, 1))


def quarters(lights):
    rows = height_of(LIGHTS_WIDTH)
    root = np.sqrt(np.clip(cut_out(lights, LIGHTS_WIDTH, Image.BOX), 0, 1))
    root = np.round(np.where(root < 0.10, 0, root) * STEPS_OF_LIGHT) / STEPS_OF_LIGHT
    quarter = LIGHTS_WIDTH // STRIPS
    columns = np.arange(-COLUMNS_BESIDE_A_STRIP, quarter + COLUMNS_BESIDE_A_STRIP)
    strips = [root[:rows, (columns + i * quarter) % LIGHTS_WIDTH] for i in range(STRIPS)]
    return Image.fromarray((np.stack(strips, -1) * 255).astype(np.uint8), "RGBA")


def blurred_on_sphere(world, degrees):
    rows, columns = world.shape
    sigma, band = degrees / 360 * columns, 16
    result = gaussian_filter1d(world, sigma, axis=0, mode="nearest")
    for row in range(0, rows, band):
        shrink = max(np.sin((row + band / 2) / rows * np.pi), 0.12)
        result[row: row + band] = gaussian_filter1d(result[row: row + band], sigma / shrink, axis=1, mode="wrap")
    return result


def as_bytes(values):
    return np.clip(values, 0, 255).astype(np.uint8)


def main(downloads, scene):
    lights, ground = read_night(downloads / "night.png")
    relief = np.asarray(Image.open(downloads / "relief.tif").convert("L"))
    coast = distance_to_coast(downloads / "land.geojson", downloads / "lakes.geojson")
    clouds = cover_of_clouds(downloads / "weather.jpg", downloads / "cold.jpg")
    land = 60 + 0.9 * np.clip(cut_out(ground, EARTH_WIDTH), 0, 130) + np.clip(0.9 * (cut_out(relief, EARTH_WIDTH) - 206), -90, 60)
    channels = [128 + coast * 127 / COAST_REACH_DEGREES, land, 255 * cut_out(clouds, EARTH_WIDTH)]
    Image.fromarray(np.stack([as_bytes(c) for c in channels], -1), "RGB").save(
        scene / "earth.jpg", quality=88, subsampling=0, optimize=True, keep_rgb=True)
    quarters(lights).save(scene / "lights.png", optimize=True)
    glow = cut_out(0.6 * blurred_on_sphere(lights, 0.35) + 0.4 * blurred_on_sphere(lights, 1.1), GLOW_WIDTH, Image.BOX)
    Image.fromarray(as_bytes(255 * np.sqrt(np.clip(glow / BRIGHTEST_GLOW, 0, 1)))).save(scene / "glow.png", optimize=True)


main(Path(sys.argv[1]), Path(sys.argv[2]))
