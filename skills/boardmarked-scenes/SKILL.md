---
name: boardmarked-scenes
description: Build animated wallpaper scenes for boardmarked - from an idea, or as a cheap native port of a Shadertoy or other GLSL shader. Use when the user wants a new wallpaper, wants a shader on the desktop, or wants to change a scene, or says that a scene costs too much GPU, is too bright, too busy or broken.
---

# Scenes for boardmarked

boardmarked draws the wallpaper all day on the graphics card of the user. A good scene is beautiful, calm and nearly free.

| To | Command | MCP tool |
|---|---|---|
| see scenes and the files of one | `boardmarked list`, `boardmarked show ID` (prints the directory) | `list_scenes`, `show_scene` with `files` |
| start a scene | `boardmarked new ID`, then edit its files | `write_scene` with all files |
| compile and measure | `boardmarked check ID` | `check_scene`; `write_scene` does it too |
| look | `boardmarked preview ID --at 5 --at 60 -o a.png`, then open the picture | `preview` |
| put it beside another | `boardmarked preview ID --compare OTHER --at 5 -o a.png` | `preview` with `compare` |
| show it on the desktop | `boardmarked use ID` | `change_settings` with `scene` |

The whole format is in `docs/scenes.md`; `boardmarked guide` prints this text and the format.

## How a scene works

A scene is a directory with `scene.toml` and GLSL files. Its passes run in order, and each one is of one of two kinds:

- **Per pixel**: a fragment shader with `mainImage`, as on Shadertoy. It runs for every pixel of the screen: 5 million
  times per frame at 3440x1440. A few sines are fine there. A loop over many objects is not.
- **Shapes**: a vertex shader places triangles, a fragment shader colors only the pixels they cover. There is no vertex
  data: the vertex shader computes each position from `gl_InstanceIndex` (which object), `gl_VertexIndex` (which corner)
  and `iTime`. This is the main lever: a shader in which each pixel tested 60 noisy glowing curves, with 2x2
  supersampling, cost 38 ms per frame. The same picture from shapes costs 0.3 ms (RTX 3070 Ti).

A pass can draw into a buffer (`target = "a"`), also a smaller one (`scale = 0.5`), and a later pass reads it. Functions
that several passes need stand in one file, `common = "common.glsl"`.

The built-in scenes are the worked examples. Read the files of the nearest one before you write:

| Scene | Technique |
|---|---|
| `contours` | a grid of cells: heights at the corners, linear in between, lines drawn from them per pixel |
| `polyhedra` | lines in 3D: one rectangle per line, its glow from the distance to the line, blend `add` |
| `drift` | particles: random numbers from the instance number, soft dots that get larger out of focus |
| `harmonograph`, `knot` | long curves: one strip of 600 to 900 pieces for each curve |
| `globe` | points on a sphere, and arcs between some of them |

## The loop

**edit → check → preview → look → fix**, one change at a time.

1. Edit a file.
2. `check` compiles and prints GPU milliseconds per frame at the user's screen size. Errors have file and line.
3. `preview` at two times that are far apart, and **look at the picture**: is it what you wanted, is it too bright?
4. Fix the first thing that is wrong.

Done means: no warnings, below 0.5 ms (below 1 ms when the picture needs it), and the pictures at all times look right.
Then show it on the desktop and check with `boardmarked status` that there is no error. The setting `scene` may hold a
list that the user made: note its old value first, and tell the user.

## From an idea

1. Say in one sentence what is on the screen, how it moves and which two or three colors it has.
2. Choose the technique with the table below, and start from the files of the built-in scene that uses it.
3. Get one still picture right. Then add slow motion, then parameters.

## Port a shader

1. **Get the source from the user.** shadertoy.com does not answer programs, so ask for: the code of *every* tab (Common,
   Buffer A to D, Image), what is set in iChannel0 to iChannel3 of each tab with its filter and wrap, the title, the
   author, the link, and the license, which is often a comment at the top.
2. **Run it unchanged as the reference**: scene `ID-ref`, one `[[pass]]` for each tab, Common as `common`. Replace only what
   does not exist here (see Traps). `check` it and keep the number.
3. **Understand the picture, not the code.** Look at the reference at three times. Write down what the viewer sees: which
   objects, how many, how they move, what is sharp and what is soft.
4. **Choose the technique** for each part with the table, and rebuild the picture as scene `ID` with the formulas of the
   original for places, motion and colors.
5. **Compare** with `--compare ID-ref` at the same times, and the cost with the number of step 2. Fix the largest
   difference first. Stop when a viewer would call it the same picture.
6. **Make it a wallpaper**: the three sections below. Then the port may differ from the reference on purpose.

## Choose the technique

| The picture has | Build it as |
|---|---|
| lines, curves, dots, stars, particles, polygons | shapes. A curve is one instance: a strip of 200 to 900 segments, a bit higher than its bright part |
| shapes with a wide glow | the bright part as shapes, the rest of the light per pixel in a buffer with `scale = 0.1`: see below |
| a height field, waves, a smooth warped pattern | a grid of cells about 12 pixels wide: the expensive function in the vertex shader, the sharp part per pixel |
| fog, clouds, glow, anything soft | per pixel into a buffer with `scale = 0.25` to `0.5`, enlarged by a last pass |
| a few solids with flat or simple light | shapes: project the corners as `polyhedra` does |
| a raymarched surface with reflections or repetition | per pixel, made cheap: see below |
| a pattern of fewer than about 20 simple operations | per pixel, as it is |

**A wide glow.** Take the light `glow(d)` of the original at distance `d`, and a small reach `R` of about 15 pixels. The
buffer sums `min(glow(d), glow(R))` over all objects: that is smooth, so a tenth of the resolution is enough. The strips
reach from `-R` to `R` and add `glow(d) - glow(R)`. A full-screen pass draws the buffer first, then the strips with
`blend = "add"`. Together they are the light of the original.

**Raymarching**, in this order: supersampling off (`AA` 1); leave the march as soon as it hits or is too far
(`if (d < 0.001 * t || t > far) break;`); shadows and reflections with 16 steps or none; only the nearest objects in the
distance function; at last `scale = 0.5` in `scene.toml`.

## Behind windows

Text and icons sit on top. Dark background, most of the screen below a quarter of full brightness, bright only in thin
or small parts. Muted colors. No flashes, no cuts, nothing that crosses the screen in less than a minute.
Dark gradients show bands: add noise of one brightness step as `contours` does.

## Parameters

Give the user the two or three constants that change the character: a color, an amount, a brightness.

```toml
[params.color]
type = "color"            # vec3 param_color; also "float", "int", "bool"
default = "#7aa2f7"
label = "Line color"
```

They stand before the first `[[pass]]`. An `int` can be the number of `instances`. Try values with `--param color=#ff8800`.

## Seamless loop

`iTime` starts again at 0 after `loop` seconds. Set `loop` to 600 or more and let all motion depend on
`float t = 6.2831853 * iTime / LOOP;` with whole numbers: `sin(3.0 * t)`, a turn by `2.0 * t`, a trip over the screen
`fract(x + 5.0 * iTime / LOOP)`. Noise moves on a circle: `noise(p + 2.0 * vec2(cos(t), sin(t)))`. Check: the pictures at 0
and at `loop - 0.03` look the same.

## Credit

A port is a derived work. In `scene.toml` keep `author` (of the original), `source` (the link) and `license`, and put
"Port of TITLE by AUTHOR" in `description`. A Shadertoy shader without a notice is CC BY-NC-SA 3.0: the port has the same
license, may not be sold, and may not be published under another one. Say this to the user.

## Scenes for the project itself

A scene that goes into the boardmarked repository has no comments, in `scene.toml` and in the shaders: use precise names,
named constants and small functions. `tools/lint-comments.py` checks it. In their own scenes users do what they like.

## Traps

- A line thinner than a pixel breaks into dashes. Keep its half width above 0.6 pixels and make it darker instead, as
  `contours` does, or take the mean of the light over the height of the pixel.
- With `blend = "add"`, a tone curve at the end (`pow`, `tanh`, `1 - exp(-c)`) cannot see the sum. Leave it out and correct
  the brightness of the parts. Only if that looks wrong, draw all into a buffer of full size and apply it in a last pass.
- `iMouse` is always 0, which often means a camera in a corner: put a slow path in its place.
- Sound, keyboard, video, cube maps and 3D textures read as black. Write a small function in their place.
- A large `const` array that is read per pixel is slow; computing the values again was 5 times faster in a test.
