# The stars and cells of the scene `shoreline`

`make_cells.py` scatters the stars from a fixed seed, without outside data, and computes the Voronoi cell of each one. It needs
Python with NumPy, SciPy and Pillow:

```
python3 tools/scene-data/shoreline/make_cells.py scenes/shoreline/cells.png
```

The sky is 6 screen heights wide and 8 high, and repeats in both directions. Each column of the picture is one star, sorted from
the first to set to the last. A pixel holds two numbers of 16 bits: red and green are x, blue and alpha are y. From the bottom:

| Row | Content |
|---|---|
| 0 | the place of the star, 8192 units for one screen height |
| 1 | x is the number of corners of its cell |
| 2 to 13 | the corners from the star, counterclockwise, plus 32768, 65536 units for one screen height |

Two cells that touch get the same whole numbers for the corners that they share, so there is no gap between them. The program
prints the number of stars, which is `instances` in `scene.toml`, and the largest distance from a star to a corner, which has to
stay below `LARGEST_CELL` in `cells.vert`.
