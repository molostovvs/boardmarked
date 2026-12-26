---
name: boardmarked-scenes
description: Build animated wallpaper scenes for boardmarked - from an idea, or as a cheap native port of a Shadertoy or other GLSL shader. Use when the user wants a new wallpaper, wants a shader on the desktop, or wants to change a scene, or says that a scene costs too much GPU, is too bright, too busy or broken.
---

# Scenes for boardmarked

boardmarked draws the wallpaper all day on the graphics card of the user. A good scene is beautiful, calm and nearly free.

| To | Command | MCP tool |
|---|---|---|
| see scenes and the files of one | `boardmarked list`, `boardmarked show ID` (prints the directory) | `list_scenes`, `show_scene` with `files` |
| start a scene | `boardmarked new ID --from SCENE`, then edit its files | `write_scene` with all files |
| compile and measure | `boardmarked check ID` | `check_scene`; `write_scene` does it too |
| look | `boardmarked preview ID --at 5 --at 300 -o a.png`, then open the picture | `preview` |
| see thin lines as they are | `boardmarked preview ID --crop 960x540+1200+300 -o a.png` | `preview` with `crop` |
| put it beside another | `boardmarked preview ID --compare OTHER --at 5 -o a.png` | `preview` with `compare` |
| show it on the desktop | `boardmarked use ID` | `change_settings` with `scene` |

The whole format is in `docs/scenes.md`; `boardmarked guide` prints this text and the format.

## How a scene works

A scene is a directory with `scene.toml` and GLSL files. Its passes run in order, and each one is of one of two kinds:

- **Per pixel**: a fragment shader with `mainImage`, as on Shadertoy. It runs for every pixel of the screen: 5 million
  times per frame at 3440x1440. A few sines are fine there. A loop over many objects is not.
- **Shapes**: a vertex shader places triangles, a fragment shader colors only the pixels they cover. There is no vertex
  data: the vertex shader computes each position from `gl_InstanceIndex` (which object), `gl_VertexIndex` (which corner),
  `iTime` and `param_*`, and passes values on with `layout(location = N) out`. This is the main lever: a shader in which
  each pixel tested 60 noisy glowing curves cost 38 ms per frame. The same picture from shapes costs 0.3 ms (RTX 3070 Ti).

Both kinds can draw into a buffer (`target = "a"`), also a smaller one (`scale = 0.1`), and a later pass reads it. Functions
that several passes need stand in one file, `common = "common.glsl"`.

The built-in scenes are the worked examples. Read the files of the nearest one before you write:

| Scene | Technique |
|---|---|
| `contours` | a grid of cells: heights at the corners, linear in between, lines drawn from them per pixel |
| `terrain`, `ocean` | a surface of strips from far to near, so that hills and waves cover each other without a depth buffer |
| `aurora` | sheets of light: thousands of soft upright quads along a curve, summed in a buffer of half size |
| `harmonograph`, `knot` | long curves: one strip of 600 to 900 pieces for each curve |
| `drift` | particles: random numbers from the instance number, soft dots that get larger out of focus |
| `starlings` | a flock: places from smooth functions of the time and the number, sorted by depth |
| `sand-figures` | particles that remember where they were: a buffer with one texel for each grain, read with `texelFetch` in the vertex shader |
| `rain` | rings that appear, live and end: their slopes are summed in a buffer, and the lake bends its reflections with it |
| `meadow`, `snowfall` | plants and trees from tens of thousands of strokes; the trees stand still and are drawn once |
| `koi`, `jellyfish` | bodies: one strip that bends, with the light of a solid from the shape of the strip |
| `polyhedra` | one solid from planes, computed per pixel in tiles of 32 x 32 pixels that know the faces near them |
| `globe`, `solar-system` | spheres with maps, per pixel; bodies sorted by depth in the vertex shader |
| `black-hole` | a table of bent paths of light in a small `rgba32f` buffer, read by the large pass |
| `cloud-sea` | a height field that a half-size pass marches, with mountains drawn on top in strips |
| `night-train` | layers that scroll at different speeds, with trees from one image and noise that a still pass draws once |
| `leaf-shadows` | soft shadows: sharp ones in a buffer, and `filter = "mipmap"` for the blur |
| `frost` | a structure from a program in an image: `branches.png` holds numbers, not colors |

## The loop

**edit → check → preview → look → fix**, one change at a time.

1. Edit a file.
2. `check` compiles, prints GPU milliseconds per frame at the user's screen size, and warns about a picture that is too dark
   or too bright and about jumps. Errors have file and line. Measure also the largest value of a parameter that sets the
   number of objects, `--param count=300`, and both ends of one that sets the brightness.
3. `preview`, and **look at the picture**: is it what you wanted?
   - The whole: two times that are far apart.
   - The motion: a strip of close moments, `--at 60 --at 61 --at 62 --at 63`. What moves far or appears suddenly?
   - The lines: one `--crop` of a detail, because a smaller picture shows them wrong.
4. Fix the first thing that is wrong.

Done means, in both themes: no warnings, below 0.5 ms (below 1 ms when the picture needs it), and all these pictures look
right. The load is ms x `fps`: 0.5 ms at 30 fps is 1.5 % of the graphics card, and slow motion looks the same with `fps = 20`.
Then show it on the desktop and check with `boardmarked status` that there is no error. The setting `scene` may hold a list
that the user made: note its old value first, and tell the user.

## From an idea

1. Say in one sentence what is on the screen, how it moves and which two or three colors it has.
2. Choose the technique with the table below, and start `--from` the built-in scene that uses it.
3. Get one still picture right. Then add slow motion, then parameters.

## Port a shader

1. **Get the source from the user.** shadertoy.com does not answer programs, so ask for: the code of *every* tab (Common,
   Buffer A to D, Image), what is set in iChannel0 to iChannel3 of each tab with its filter and wrap, the title, the
   author, the link, and the license, which is often a comment at the top.
2. **Run it unchanged as the reference**: scene `ID-ref`, one `[[pass]]` for each tab, Common as `common`. Replace only what
   does not exist here (see Traps). `check` it and keep the number.
3. **Understand the picture, not the code.** Look at the reference at three times. Write down what the viewer sees: which
   objects, how many, how they move, what is sharp and what is soft. Where large parts are pure white or one full color,
   the objects are hidden: multiply the final color of the reference by 0.2 and look again.
4. **Choose the technique** for each part with the table, and rebuild the picture as scene `ID` with the formulas of the
   original for places, motion and colors.
5. **Compare** with `--compare ID-ref` at the same times, and the cost with the number of step 2. Fix the largest
   difference first. A calm, dark original: stop when a viewer would call it the same picture. A bright or fast one: match
   only objects, places and shapes, against the darkened reference, and leave light and speed to step 6.
6. **Make it a wallpaper**: the sections "Behind windows", "Both themes", "Parameters" and "Seamless loop". Then the port differs
   from the reference on purpose.

## Choose the technique

Choose by what the viewer sees, not by how the original computes it. Lines, frames and dots that a raymarcher finds are
still lines, frames and dots, also when `mod()` repeats them without end.

| The picture has | Build it as |
|---|---|
| lines, curves, dots, stars, particles, polygons, wire frames | shapes. A curve is one instance: a strip of 200 to 900 segments, a bit higher than its bright part. Several curves in one strip: repeat the last corner of one and the first of the next |
| the same without end: a lattice, a tunnel, a field | shapes, one instance for each object that the screen can show: see below |
| things that come and go: drops, sparks, fireflies | shapes, one instance for each life: see "Seamless loop" |
| shapes with a wide glow | the bright part as shapes, the rest of the light in a buffer with `scale = 0.1`: see below |
| a height field, waves, a smooth warped pattern | a grid of cells about 12 pixels wide: the expensive function in the vertex shader, the sharp part per pixel |
| curtains, ribbons, smoke trails, sheets of light | shapes: soft quads along a curve with `blend = "add"` into a buffer with `scale = 0.5`, as `aurora`. Each quad is several times wider than the distance to the next one, or stripes appear, and its light is divided by its width |
| fog, clouds, glow, anything soft | per pixel into a buffer with `scale = 0.25` to `0.5`, enlarged by a last pass |
| a few solids with flat or simple light | shapes: project the corners in the vertex shader. A single one: per pixel in small tiles around it, as `polyhedra` |
| something that does not move: a forest, a wall, a table of numbers | any technique, in a pass with `still = true`: it is drawn once, so it can cost 10 ms |
| a raymarched solid surface with reflections | per pixel, made cheap: see below |
| a pattern of fewer than about 20 simple operations | per pixel, as it is |

**Repetition.** Take the nearest 5 or 6 layers of cells. In each one, count the columns and rows that the
camera can see, and give them the instances in order. A turned camera sees more: compute the edges of the screen after the
turn. A new layer starts at brightness 0. `instances` has to be enough for the widest screen, so count with `--size
5120x1440`. An instance that is not needed puts all its corners on one point, `gl_Position = vec4(0, 0, 0, 1); return;`,
which is nearly free: 64640 instances, of which 21:9 needs about half, cost 0.2 ms in a test.

**A wide glow** of a few dozen objects: take the light `glow(d)` of the original at distance `d`, and a small
reach `R` of about 15 pixels. The buffer sums `min(glow(d), glow(R))` over all objects: that is smooth, so a tenth of the
resolution is enough. The strips reach from `-R` to `R` and add `glow(d) - glow(R)`. A full-screen pass draws the buffer
first, then the strips with `blend = "add"`. Together they are the light of the original. For more objects, draw one large
soft quad for each into the buffer (`vert`, `target` and `scale` in one pass).

**Raymarching**, in this order: supersampling off (`AA` 1); leave the march as soon as it hits or is too far
(`if (d < 0.001 * t || t > far) break;`); shadows and reflections with 16 steps or none; only the nearest objects in the
distance function; at last `scale = 0.5` in `scene.toml`.

## Behind windows

Text and icons sit on top. In the dark theme most of the screen stays below a quarter of full brightness, and only thin or
small parts are bright; in the light theme it is the other way round. `check` prints the shares and warns. One hue, or two
that are close or come from nature, with low saturation: a neon mix looks cheap after an hour. No flashes, no cuts.

Slow means: a minute or more to cross the screen, or to fly past the nearest object; four minutes or more for a turn; a
second to appear. The user can change the speed with the setting `scenes.ID.speed`, so it needs no parameter.

Dark gradients show bands: add noise of one brightness step as `contours` does.

Screens are 16:9 to 32:9, so place things by height, and scale widths of lines with `iResolution.y / 1440.0`. Perspective
stretches objects far from the middle: project each one as if it were in the middle, then shift it.

## Both themes

The desktop changes between dark and light, and the scene goes with it: `iLight` is 0 in the dark theme and 1 in the light
one, and runs from one to the other in a second. Design both pictures, do not invert one. What glows at night is ink,
watercolor or pale daylight on warm white paper in the other: `rain` is lamps on black water, and gray rings in a pale
morning. The darkest parts of the light picture stay above half brightness, except for thin lines.

- One shader makes both: `mix(night, day, iLight)` for the colors, and `light = "#8a7864"` beside the `default` of a color.
- `blend = "add"` cannot be seen on white. `blend = "over"` adds light with alpha 0 and covers like ink with alpha 1.
- Shapes on paper need a background. A full-screen pass before them draws it, and in the dark theme its vertices go to one
  point, so that it costs nothing there: `paper.vert` in `drift`.
- Ink that adds up gets darker with each layer, so make it paler when a parameter raises the number of layers.
- `check` and `preview` take `--theme light`; without it they take the theme of the wallpaper. Look at both after each change of a color.

## Parameters

Give the user the two or three constants that change the character: a color, an amount, a brightness.

```toml
[params.color]
type = "color"            # vec3 param_color; also "float", "int", "bool"
default = "#7aa2f7"
label = "Line color"
```

They stand before the first `[[pass]]`. An `int` can be the number of `instances`. Try values with `--param color=#ff8800`.
Colors are sRGB values as on Shadertoy: the screen shows the numbers that a shader writes, `param_color` is `#7aa2f7`
divided by 255, and `blend = "add"` adds these numbers, all without a conversion.

## Seamless loop

`iTime` starts again at 0 after `loop` seconds. Set `loop` to 600 or more and let all motion depend on
`float t = 6.2831853 * iTime / LOOP;` with whole numbers: `sin(3.0 * t)`, a turn by `2.0 * t`, a trip over the screen
`fract(x + 5.0 * iTime / LOOP)`. Noise moves on a circle: `noise(p + 2.0 * vec2(cos(t), sin(t)))`. A flight through a
repeating world passes a whole number of cells, and their random numbers repeat after as many.

**Things that come and go** live a whole number of times in the loop, each at its own time and with new random numbers
for each life. The light is 0 at the start and at the end of a life:

```glsl
float lives = 120.0;                      // in one loop, a whole number; can differ from object to object
float progress = iTime / LOOP * lives + random(uvec2(gl_InstanceIndex, 977)).x;
float age = fract(progress);              // 0 to 1
int life = int(progress) % int(lives);    // the life that is cut by the end of the loop goes on after it
vec4 place = random(uvec2(gl_InstanceIndex, life));    // random() is in common.glsl of rain
```

A long loop needs whole numbers in the code, too: a `float` product with a time of 1000 seconds moves in visible steps. Take
the turns from `int(iTime)` and add the rest: `float((int(iTime) * turns) % LOOP) + fract(iTime) * float(turns)`, divided by
`LOOP`. A turn backwards is a minus sign in front of this phase.

`check` compares the frames at the end of the loop and at some times in it. `--at LOOP-0.03 --at 0` shows a jump that it
names.

## Credit

A port is a derived work. In `scene.toml` keep `author` (of the original), `source` (the link) and `license`, and put
"Port of TITLE by AUTHOR" in `description`. Leave out what is not known, take the author from the license line if there is
one, and tell the user what is missing. A Shadertoy shader without a notice is CC BY-NC-SA 3.0: the port has the same
license, may not be sold, and may not be published under another one. Say this to the user.

## Scenes for the project itself

A scene that goes into the boardmarked repository has no comments, in `scene.toml` and in the shaders: use precise names,
named constants and small functions. `tools/lint-comments.py` checks it. In their own scenes users do what they like.

## Traps

- A line thinner than a pixel breaks into dashes. Keep its half width above 0.6 pixels and make it darker instead, as
  `contours` does, or take the mean of the light over the height of the pixel.
- With `blend = "add"`, a tone curve at the end (`pow`, `tanh`, `1 - exp(-c)`) cannot see the sum. Leave it out and correct
  the brightness of the parts. If that looks wrong, draw all into a buffer and apply it in a last pass: `scale = 0.5`
  is enough for soft light, thin lines need the full size.
- `iResolution` is the size of the target of the pass. In a buffer with `scale = 0.5` a width of 2 pixels is 4 pixels on the
  screen, so give sizes of shapes in parts of the height.
- `%` with a negative number on the left is undefined in GLSL and jumps at the end of the loop: add the period first,
  `(x + n) % n`.
- `normalize` of a vector of length 0, at the tip of a shape or the end of a curve, is NaN, and a blur makes black blocks of it.
- `check` looks for jumps in a picture 720 pixels wide. What is thinner than a pixel there blinks and counts as a jump, and
  so does a small thing that is fast. Give it a smallest width in pixels of the target and a paler tone, soften hard edges by
  one pixel, and blur a fast part along its way over about two frames.
- The user can set the speed to 16. Run `check --speed 16`, and look at a strip with half a second between the pictures. Let
  what is fine and fast get calmer when `iTimeDelta` is large, as the sea in `ocean` does.
- With `blend = "over"` on the screen, alpha has 256 steps too. A large face that gets slowly brighter flips as a whole: add
  the noise for gradients to alpha as well as to the color.
- An instance with 4 corners costs more than its corners: put 20 or more small strokes into one instance when there are
  more than about 20000 of them, as `snowfall` does.
- `mod(x, n)` with floats can return `n` instead of 0 when `x` is a multiple of `n`, and then one object jumps. Count with
  `int` and `%`.
- `iMouse` is always 0, which often means a camera in a corner: put a slow path in its place.
- Sound, keyboard and video do not exist: such a channel is `""` and reads as black. A shader that reads a cube map or a 3D
  texture does not compile. Write a small function in their place.
- A large `const` array that is read per pixel is slow; computing the values again was 5 times faster in a test.
