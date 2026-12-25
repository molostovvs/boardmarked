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
scale = 1.0         # drawing resolution, 0.1 to 1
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
format = "rgba16f"       # or "rgba32f", "rgba8"
scale = 0.5              # of the drawing resolution, for buffers

[[pass]]
frag = "image.frag"
channels = ["a", "noise.png"]   # iChannel0 to iChannel3: a buffer or an image file, "" for none
```

`frag = "image.frag"` at the top level is short for one `[[pass]]` that draws to the screen.

A channel can also be a table: `{ source = "a", filter = "nearest", wrap = "repeat" }`. `filter` is `linear`
(default), `nearest` or `mipmap`; `wrap` is `clamp` (default for buffers) or `repeat` (default for images).

An image is a PNG or JPEG file and stands upright: (0, 0) is its bottom left corner, as with VFlip on Shadertoy.

A buffer that reads itself, or a buffer that a later pass writes, gets the content of the previous frame.

## Geometry

A pass with a vertex shader draws shapes instead of filling the screen. No vertex data exists: compute positions
from `gl_VertexIndex` and `gl_InstanceIndex`. This is much cheaper than testing every pixel against every shape.

```toml
[[pass]]
vert = "lines.vert"
frag = "lines.frag"
topology = "triangle-strip"   # or "triangles", "lines", "points"
vertices = 4                  # of one instance
instances = 2000              # a number, or the name of an int parameter
blend = "add"                 # or "alpha", "none" (default)
```

Passes with the same target draw on top of each other; the first one starts from black.

## In the shaders

GLSL 4.60 for Vulkan. A fragment shader has either `mainImage`, or its own `main` and `layout(location = 0) out vec4`.

| Name | Meaning |
|---|---|
| `iResolution` | size of the target of this pass in pixels, `vec3` |
| `iTime`, `iTimeDelta`, `iFrame`, `iFrameRate` | animation time in seconds, step, number and rate of frames |
| `iChannel0` … `iChannel3` | the channels, `sampler2D` |
| `iChannelResolution[4]`, `iChannelTime[4]` | as on Shadertoy |
| `iDate` | year, month, day, seconds of the day |
| `iMouse` | always 0: a wallpaper gets no input |
| `param_<name>` | a parameter from `scene.toml` |

`fragCoord` starts at the bottom left, as on Shadertoy. Animation time stands still while the wallpaper is hidden.

## Engines

`engine = "terrain"` in place of passes selects a scene that is written in C. It always draws at full resolution.
