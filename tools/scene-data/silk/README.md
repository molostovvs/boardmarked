# The threads of the scene `silk`

`weave_cloth.py` runs the sorting networks of the scene and writes who lies where into `threads.png`, from fixed seeds and
without outside data. It needs Python with NumPy and Pillow:

```
python3 tools/scene-data/silk/weave_cloth.py scenes/silk
```

Every thread has a number, and its color is this number. [Batcher's bitonic sorting network](https://dl.acm.org/doi/10.1145/1468075.1468121)
sorts the threads, in the form in which all comparators point the same way: 21 layers for 64 threads, 15 for 32 and 10 for 16. At
the end of a network the colors are one smooth gradient. Then each thread gets a random tag, and the same network sorts by the
tags. This mixes the colors again: sorting by random tags is a usual way to shuffle without a sign of who went where. After 6
random orders the cloth begins again, so it has no end.

The program stops when one of its networks does not sort, or when the end of the cloth does not fit its beginning.

| Columns of `threads.png` | Content |
|---|---|
| 0 to 15, 16 to 47, 48 to 111 | the cloth of 16, 32 and 64 threads. A row of the picture, from the bottom, is a layer of the network, and the last row of each network is the finished order. Red: the number of the thread; green and blue: its place before and after the layer; alpha: 0 goes below, 1 stays, 2 goes over, and 4 more in a layer that turns whole sheets over. The threads stand in the order of drawing |
| 112 to 114 | where the layer starts and ends within the length of its network, 16 bits each |
| 115 to 117 | red: the layer at this part of the length of a network |

`threads.vert` repeats `CLOTHS_IN_A_LOOP` and the numbers in alpha, so change them in both.
