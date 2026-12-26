# The land and the roads of the scene `roads`

`make_roads.py` makes the land, the roads and the light of the moon from fixed seeds, without outside data. It needs Python with
NumPy, SciPy and Pillow, and takes about 25 seconds:

```
python3 tools/scene-data/roads/make_roads.py scenes/roads
```

1. A coast is drawn by hand as a few lines with a width. Mountains rise along other lines, and rivers cut into them: the
   stream-power law, solved with the implicit method of [Braun and Willett](https://doi.org/10.1016/j.geomorph.2012.10.008).
2. 26000 places lie on the land, and a Delaunay triangulation joins neighbours. A road costs its length, and more where it climbs,
   where the ground is steep and where it is high. No road crosses the water.
3. [Dijkstra's algorithm](https://doi.org/10.1007/BF01386390) finds the cheapest way from each place to each of 8 roots.
   190 places are towns. A town counts as 61 travellers, any other place as one, and a road is as wide as many travellers use it.

| File | Content |
|---|---|
| `terrain.png` | red and green: height, 16 bits; blue: distance from the shore |
| `moonlight.png` | red: how much moonlight comes past the hills; green: how much of the sky is open |
| `roads.png` | three texels for each road of a tree: its place; the next road toward the root and the distance from it; the travellers, whether it is the busiest of those that meet there, and whether it is an end. The top row holds the towns |
| `distances.png` | the distance from each root on a coarse map, two roots in one tile; places that no road reaches are at the largest value |
| `table.glsl` | the sizes of these tables |

`common.glsl` of the scene repeats `WIDTH`, `DEPTH`, `HIGHEST`, `MOON` and `LARGEST_REACHED`, so change them in both.
