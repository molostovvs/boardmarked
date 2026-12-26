# Scenes

A scene is a directory with a `scene.toml` and its shaders. boardmarked looks for scene `orbits` in this order:

1. `$XDG_DATA_HOME/boardmarked/scenes/orbits` — your scenes
2. `<install prefix>/share/boardmarked/scenes/orbits` — the scenes that come with boardmarked

The id is the directory name: lowercase letters, digits and `-`. Saving a file of the scene on screen reloads it. A
shader with an error changes nothing on screen; `boardmarked status` shows the message with file and line.

## The smallest scene

`scene.toml`:

```toml
name = "Pulse"
frag = "image.frag"
```

`image.frag`, with the same rules as on Shadertoy:

```glsl
void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    float d = abs(length(p) - 0.5 - 0.1 * sin(iTime));
    fragColor = vec4(vec3(0.01 / d), 1.0);
}
```

`boardmarked new pulse` writes these files, `boardmarked check pulse` compiles them and measures the cost.

## scene.toml

```toml
name = "Orbits"
description = "One short line for the scene list"
author = "Name"
license = "MIT"                                  # of the shaders
source = "https://www.shadertoy.com/view/XXXXXX" # where they come from
tags = ["geometric", "calm"]

fps = 30            # the rate the scene was made for
scale = 1.0         # drawing resolution, 0.1 to 1; the desktop enlarges the picture
loop = 3600         # seconds until iTime starts again at 0; make the motion end where it began. Default: 14400

common = "common.glsl"   # goes in front of every shader

[params.color]           # a setting for the user, `param_color` in the shaders
type = "color"           # vec3
default = "#7aa2f7"
light = "#2e4a8f"        # the default in the light theme; then the user can set one value for each theme
label = "Line color"

[params.count]
type = "int"             # int; also "float" and "bool"
default = 12
min = 1
max = 64

[[pass]]                 # passes run in this order
target = "a"             # buffer a, b, c or d; without a target the pass draws to the screen
frag = "buffer-a.frag"
format = "rgba16f"       # the default, or "rgba32f" as on Shadertoy, or "rgba8"
scale = 0.5              # of the drawing resolution, for buffers
still = true             # drawn once and kept, for buffers without motion; the default is false

[[pass]]
frag = "image.frag"
channels = ["a", "noise.png"]   # iChannel0 to iChannel3: a buffer or an image file, "" for none
```

`frag = "image.frag"` at the top level is short for one `[[pass]]` that draws to the screen.

A channel can also be a table: `{ source = "a", filter = "nearest", wrap = "repeat" }`. `filter` is `linear`
(default), `nearest` or `mipmap`; `wrap` is `clamp` (default for buffers) or `repeat` (default for images).

An image is a PNG or JPEG file and stands upright: (0, 0) is its bottom left corner, as with VFlip on Shadertoy.

A buffer that reads itself, or a buffer that a later pass writes, gets the content of the previous frame. Buffers start
at 0, and start again when the size of the monitor changes; `iFrame` is 0 then.

A pass with `still = true` is drawn once, and later frames only read its buffer. It is drawn again when the wallpaper comes
back, when its size or a parameter changes, and in each frame while the theme changes. So it can use parameters, `iLight` and
images, but `iTime` and `iFrame` stand still in it, and it can read only other still buffers. Use it for everything
expensive that does not move: a landscape, a table of numbers, thousands of leaves.

A parameter needs `type` and `default`. `min`, `max` and `label` are optional, a color and a bool have no `min` and
`max`. An `int` without them goes from -16777216 to 16777216. All files are in the directory of the scene or below it. A
key that is not in this document is an error.

## Limits

| What | At most |
|---|---|
| passes, parameters, image files | 16 of each |
| channels of a pass | 4 |
| name of a parameter, name of a file | 31 and 127 characters |
| a shader with all files that it includes | 4 MiB of text, and 8 files deep |
| compiling a shader | 10 s and 512 MiB of memory for `glslc` |
| an image file | 64 MiB, and 8192 pixels on a side |
| `scene.toml` | 1 MiB |
| all images of a scene, with 4 bytes for each pixel | 256 MiB, which is one image of 8192x8192 |
| vertices of a pass, times its instances | 1048576 |
| instructions of a shader | 65536 |
| instructions of a vertex shader for all vertices of a pass | about 17 billion, and once more for its loops |

The instructions are those of SPIR-V, after each call of a function is replaced by the function, and each short loop by
all its passes. Every number in a large array counts as 4. The scenes that come with boardmarked need at most 4200.

## Geometry

A pass with a vertex shader draws shapes instead of filling the screen. No vertex data exists: compute positions
from `gl_VertexIndex` and `gl_InstanceIndex`. This is much cheaper than testing every pixel against every shape.

```toml
[[pass]]
vert = "lines.vert"
frag = "lines.frag"
topology = "triangle-strip"   # the default, or "triangles", "lines", "points"
vertices = 4                  # of one instance
instances = 2000              # a number (default 1), or the name of an int parameter with a min and a max
blend = "add"                 # or "over", "alpha", "none" (default)
cull = "back"                 # or "front", "none" (default)
```

`gl_Position` is as in OpenGL: -1 to 1, and y points up. There is no depth buffer, later shapes cover earlier ones. A
pass draws at most 1048576 vertices.

`cull = "back"` leaves out the triangles whose corners go clockwise on the screen, as in OpenGL. On a surface that is
drawn from far to near, these are the sides that look away: something in front covers them anyway.

Passes with the same target follow each other and draw on top of each other; the first one starts from black. `blend`
also works for a pass without a vertex shader.

## In the shaders

GLSL 4.60 for Vulkan. A fragment shader has either `mainImage`, or its own `main` and `layout(location = 0) out vec4`.
`#include "file.glsl"` works on a line of its own; a `#version` line is not needed and is ignored.

| Name | Meaning |
|---|---|
| `iResolution` | size of the target of this pass in pixels, `vec3` |
| `iTime`, `iTimeDelta`, `iFrame`, `iFrameRate` | animation time in seconds, step, number and rate of frames |
| `iChannel0` … `iChannel3` | the channels, `sampler2D` |
| `iChannelResolution[4]`, `iChannelTime[4]` | as on Shadertoy |
| `iDate` | year, month from 0, day, seconds of the day |
| `iMouse` | always 0: a wallpaper gets no input |
| `param_<name>` | a parameter from `scene.toml`, with the value for the theme |
| `iLight` | 0 in the dark theme, 1 in the light theme, and between them for about a second after a change |

`fragCoord` starts at the bottom left, as on Shadertoy. Animation time stands still while the wallpaper is hidden.

The user can set the speed up to 16. Then one frame at 30 fps is half a second of `iTime`, and `iTimeDelta` is as large. A
simulation in a buffer has to stand that: limit its step, `min(iTimeDelta, 0.05)`, or compute the state from `iTime`.

`iTimeDelta` is the speed divided by `iFrameRate` in every frame, also in the first one and in one that a stopped wallpaper
draws for a new setting. Only a scene that needs the previous frame gets 0 in frames where `iTime` stands still, so that the
sum of all steps is the time. `iFrameRate` is 30 for a still picture (`fps = 0`).

A shader with `mainImage` follows the rules of Shadertoy: variables without a value are 0, alpha is ignored, NaN is
black, and names such as `sample`, `buffer` or `texture2D` are free to use. A channel is an image or a buffer: a shader
that reads a cube map or a 3D texture does not compile, and neither does one that needs an optional feature of graphics
cards, such as `double`. In a shader with its own `main`, `gl_FragCoord` starts at the top left on the screen and at the
bottom left in a buffer.

One pixel or vertex goes through loops at most about 65536 times in total, then its loops end. When a pass has many
vertices, their loops end earlier: with 100000 vertices and 100 instructions in the loop after about 1700 times.

boardmarked draws a scene that did not come with it in small sizes first. When a frame in the size of the monitor would
take more than 100 ms (500 ms with a software driver), the monitor keeps the scene it shows, and `boardmarked status` says
how slow the new one is. A scene that becomes that slow later is taken away after some seconds: a list goes on with the
next scene, and otherwise `terrain` comes.

## Light and dark

The desktop can change between a dark and a light theme at any time. `iLight` says which one it is, and a parameter with
`light` changes together with it. A scene that uses neither looks the same in both themes.

`blend = "add"` can only make a picture brighter, so on a light background nothing would be visible. `blend = "over"` works for
both: the result is `color + below * (1 - alpha)`. With alpha 0 the color is added like light, with alpha 1 it covers what is
below, and a black color with alpha 0.3 darkens like ink. So one shader can go from light on black to ink on paper:

```glsl
color = mix(vec4(glow * param_color, 0.0), vec4(param_color, 1.0) * line, iLight);
```

## Trying a scene

`boardmarkedd` can draw a scene without a desktop:

```sh
boardmarkedd check orbits --size 3440x1440 --param count=64 --at 330
boardmarkedd render orbits /tmp/orbits --size 1720x720 --param count=20 0 2.5 60   # /tmp/orbits-0.ppm and so on
```

Both draw the dark theme; `--theme light` draws the other one, and `--param` then sets the value for it. `--speed 16` gives the
frames the `iTimeDelta` that they have on the desktop at this speed, 0 to 16, with the `fps` of `scene.toml`. `check` then also
looks for jumps in steps of that size: something that appears in less than one frame is a jump at this speed.

`check` prints one JSON object:

| Key | Meaning |
|---|---|
| `ok` | false when there is an error. Then only `errors` and `warnings` follow |
| `width`, `height` | the size that was measured: `--size` times the `scale` of `scene.toml` |
| `device` | the name of the GPU |
| `at` | the animation time of the picture and of `gpu_ms` in seconds, from `--at`. Default: 10, or a moment where a frame takes clearly longer |
| `gpu_ms` | the GPU time of a frame, without the `still` passes |
| `vram_mb` | the memory of the buffers and images |
| `compile_ms` | the time to open the scene |
| `scale` | the largest drawing resolution that keeps a frame below about 2 ms |
| `mean`, `peak`, `darkest` | brightness of the picture from 0 to 255; a thousandth of the pixels is brighter than `peak`, and one is darker than `darkest` |
| `dark`, `dim`, `bright` | the shares of the picture below a quarter, below half, and above three quarters of full brightness, 0 to 1 |
| `errors` | a list of objects with `file`, `line` and `message` |
| `warnings` | a list of texts |

The keys from `mean` to `bright` are missing when the graphics driver is too slow to look at a picture. A scene that is too slow
even at the lowest scale is an error.

A warning says that the picture is black, has one color or does not move; that a frame takes more than 1 ms; or that the
picture jumps. In the dark theme it also says that the picture is too dark to see (`peak` below 40) or too bright behind text
(`dark` below 0.5). In the light theme it says that the picture is too pale to see (`peak` minus `darkest` below 40) or too dark
behind text (`bright` below 0.5, or `dim` above 0.1, because black text needs a background above half brightness). For jumps,
`check` compares neighbouring frames at the end of the loop, and at 15 moments spread over it, such as a half, a third and
a quarter of it. So it finds a loop that does not close, but not every jump that happens once in the middle. At the same
moments it looks for a frame that takes longer, and for a picture that is too bright or too dark behind text.

`render` with `--scale 0.5` writes pictures of half the size: the desktop does the enlarging. It stops with a message and
exit code 1 when a frame of a scene that did not come with boardmarked would take more than 100 ms (500 ms with a software
driver), when 20 of the earlier frames that a scene needs take more than 50 ms each, or when a picture is not ready after 25 s.

## Compiling

boardmarked compiles shaders with the program `glslc` when a scene opens, and keeps the result in
`$XDG_CACHE_HOME/boardmarked`, at most 32 MiB. The scenes that come with boardmarked have a file `shaders.bin` with the
compiled shaders and need no `glslc`; `boardmarkedd compile SCENE FILE` writes such a file. In other scenes boardmarked
ignores it: nobody can see what compiled shaders do.
