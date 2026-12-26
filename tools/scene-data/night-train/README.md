# The trees of the scene `night-train`

`draw_trees.py` grows the 18 trees and bushes of `scenes/night-train/trees.png` from fixed seeds, without outside data. It
needs Python with NumPy and Pillow:

```
python3 tools/scene-data/night-train/draw_trees.py scenes/night-train/trees.png
```

The picture has 3 × 2 cells, and its red, green and blue channels hold 6 trees each. A new order of `SPRITES` also needs the
numbers in `sprite_for` of `scenes/night-train/land.vert`.
