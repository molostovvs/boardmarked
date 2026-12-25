# Internals

Facts from outside that the code depends on and cannot show: what drivers and compositors do. The code has no comments,
so this is where to look when something seems pointless. Each entry starts with the name that you find in the code.

## Daemon

## Vulkan

## Terrain

- `ROWS`, `COLUMNS`: a GPU takes in only so many triangles per clock, however small they are. Nearly all the time of this
  scene goes there, and hardly any into its pixels, so a finer mesh costs time even where nobody sees it.
- `cull = "back"` saves a tenth of the GPU time and changes no pixel: the rows go from far to near, so the near side of a
  hill covers its far side anyway.
- `line_spacing` comes from the slope of the ground, not from `fwidth`: a GPU takes derivatives from blocks of 2 x 2 pixels,
  and at the edge of a hill such a block sees two hills. That draws dotted edges that flicker.
- `whole_turns`: a wave fits into the loop only when it turns a whole number of times.

## Shader engine

- `bottom_row_first`, `top_row_first`: WebGL stores a buffer with its bottom row first and shaders from there count on
  it. The screen of Vulkan starts at the top. So only a pass to the screen is flipped, together with `gl_FragCoord` and
  the sign of `dFdy`.
- `LARGEST_OFFSET_ALIGNMENT`: Vulkan does not allow a device to ask for more than 256 bytes.
- `LOOP_LIMIT`: a shader that runs for some seconds makes the driver reset the GPU (Xid 109 on NVIDIA), and the whole
  desktop stands still until then. Vulkan cannot interrupt a draw, so the loops of a shader count themselves.
- `passes_of_short_counting_loop`: a driver unrolls a short loop only when nothing inside of it is counted, so these are
  counted once, before they begin.
- `goes_into_fract`, `NO_CONTRACTION`: a driver may join a multiplication and an addition, which rounds once instead of
  twice, and it decides that anew at each place. Then `hash(i + 1.0)` in one pixel differs from `hash(i)` in the next, and
  `fract(sin(x) * 43758.5)` makes a visible seam of it.
- `bm_dot`: NVIDIA rounds the sum inside of `dot()` differently from place to place, also with `NO_CONTRACTION`. The
  same happens in `length()`, which stays as it is: its error is too small to see in usual noise.
- `bm_finish`: NaN in a color is black in WebGL, and undefined in Vulkan.
- `PATCH_VERSION`: is a part of the cache key. SPIR-V in the caches of users stays as it was until this number changes.
- `growing_widths`: few pixels do not fill the GPU, so a small picture looks slower per pixel than a large one. And the
  time of an unknown shader is only safe to find out in small steps, because a long draw stops the desktop.
- `median_gpu_ms_at_full_clocks`: an idle GPU runs at a low clock, and needs some time under load to leave it.
- `check` draws in a child process, because a bad shader can crash the driver inside of the process.

## Rust programs

## Tests

- `anonymous_kb`: the NVIDIA driver maps files whose pages come and go, so the resident size of a process says nothing
  about a leak. Memory without a file does.
- `ENDLESS_LOOPS` do not end by themselves. Without `LOOP_LIMIT` they stop the GPU of the desktop that runs the test.
