# Scenes

A scene is a directory with a `scene.toml` and its shaders. boardmarked looks for scene `orbits` in this order:

1. `$XDG_DATA_HOME/boardmarked/scenes/orbits` — your scenes and imports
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

A parameter needs `type` and `default`. `min`, `max` and `label` are optional, a color and a bool have no `min` and
`max`. All files are in the directory of the scene or below it. A key that is not in this document is an error.

## Geometry

A pass with a vertex shader draws shapes instead of filling the screen. No vertex data exists: compute positions
from `gl_VertexIndex` and `gl_InstanceIndex`. This is much cheaper than testing every pixel against every shape.

```toml
[[pass]]
vert = "lines.vert"
frag = "lines.frag"
topology = "triangle-strip"   # or "triangles", "lines", "points"
vertices = 4                  # of one instance
instances = 2000              # a number (default 1), or the name of an int parameter with a min and a max
blend = "add"                 # or "alpha", "none" (default)
cull = "back"                 # or "front", "none" (default)
```

`gl_Position` is as in OpenGL: -1 to 1, and y points up. There is no depth buffer, later shapes cover earlier ones. A
pass draws at most 16777216 vertices.

`cull = "back"` leaves out the triangles whose corners go clockwise on the screen, as in OpenGL. On a surface that is
drawn from far to near, these are the sides that look away: something in front covers them anyway.

Passes with the same target follow each other and draw on top of each other; the first one starts from black. `blend`
also works for a pass without a vertex shader.

## In the shaders

GLSL 4.60 for Vulkan. A fragment shader has either `mainImage`, or its own `main` and `layout(location = 0) out vec4`.
`#include "file.glsl"` works; a `#version` line is not needed and is ignored.

| Name | Meaning |
|---|---|
| `iResolution` | size of the target of this pass in pixels, `vec3` |
| `iTime`, `iTimeDelta`, `iFrame`, `iFrameRate` | animation time in seconds, step, number and rate of frames |
| `iChannel0` … `iChannel3` | the channels, `sampler2D` |
| `iChannelResolution[4]`, `iChannelTime[4]` | as on Shadertoy |
| `iDate` | year, month from 0, day, seconds of the day |
| `iMouse` | always 0: a wallpaper gets no input |
| `param_<name>` | a parameter from `scene.toml` |

`fragCoord` starts at the bottom left, as on Shadertoy. Animation time stands still while the wallpaper is hidden.

A shader with `mainImage` follows the rules of Shadertoy: variables without a value are 0, alpha is ignored, NaN is black,
and names such as `sample`, `buffer` or `texture2D` are free to use. A channel is
an image or a buffer: a shader that reads a cube map or a 3D texture does not compile. In a shader with its own `main`,
`gl_FragCoord` starts at the top left on the screen and at the bottom left in a buffer.

One pixel or vertex goes through loops at most about 65536 times in total, then its loops end. So a loop without an end
is slow, but it does not stop the desktop.

## Trying a scene

`boardmarkedd` can draw a scene without a desktop:

```sh
boardmarkedd check orbits --size 3440x1440
boardmarkedd render orbits /tmp/orbits --size 1720x720 --param count=20 0 2.5 60   # /tmp/orbits-0.ppm and so on
```

`check` prints one JSON object: `ok`; `gpu_ms`, the GPU time of a frame; `vram_mb`, the memory of the buffers and images;
`compile_ms`; `scale`, the largest drawing resolution that keeps a frame below about 2 ms; `errors`, a list of objects
with `file`, `line` and `message`; and `warnings`, such as `the picture is black`. With an error there are only `ok`,
`errors` and `warnings`. A scene that is too slow even at the lowest scale is an error.

`render` with `--scale 0.5` writes pictures of half the size: the desktop does the enlarging.

## Compiling

boardmarked compiles shaders with the program `glslc` when a scene opens, and keeps the result in
`$XDG_CACHE_HOME/boardmarked`, at most 32 MiB. The scenes that come with boardmarked have a file `shaders.bin` with the
compiled shaders and need no `glslc`; `boardmarkedd compile SCENE FILE` writes such a file.

## Engines

`engine = "terrain"` in place of passes selects a scene that is written in C. It always draws at full resolution.
