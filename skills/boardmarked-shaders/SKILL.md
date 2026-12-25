---
name: boardmarked-shaders
description: Bring a Shadertoy shader or an own idea to the desktop as a boardmarked animated wallpaper, and make it cheap, calm and adjustable. Use when the user wants a shader as wallpaper, wants a new or changed wallpaper scene, or says that a wallpaper scene costs too much GPU, is too bright, too busy or broken.
---

# Shaders for boardmarked

A **scene** is a directory with `scene.toml` and GLSL files, written with the rules of Shadertoy (`mainImage`, `iTime`,
`iResolution`, `iChannel0`…). `boardmarked show ID` prints its directory and settings. The daemon loads every saved file
at once, and a file with an error leaves the old picture on screen, so edit in place.

If the boardmarked MCP server is connected, its tools `write_scene`, `check_scene`, `preview` and `change_settings` do
the same as the commands here, and `preview` returns the picture directly.

## The loop

1. Edit a file of the scene.
2. `boardmarked check ID` compiles it. Errors have file and line. It prints GPU milliseconds per frame at the user's
   screen size.
3. `boardmarked preview ID --at 5 -o a.png`, then **look at the picture**. Compare a second one from `--at 40`.
4. Fix the first thing that is wrong, and start again at 1.

Done means: `check` works without warnings, costs below 1 ms (below 2 ms if the user wants this very shader), and both
pictures look right and suit a desktop. Then `boardmarked use ID`, and `boardmarked status` shows no error.

## Get the shader

- **Idea, no source**: `boardmarked new ID` writes the smallest scene; continue with the loop.
- **File or code**: `boardmarked import FILE` (GLSL or JSON), or `-` for stdin with `--name "Its name"`.
- **Link**: `boardmarked import URL` works only with the user's API key. Without a key the source has to come from the
  user's browser, because shadertoy.com answers programs with a challenge page. Ask the user for one of these:
  1. Once: `boardmarked import --bookmarklet | wl-copy`, and save that line as the address of a bookmark. Then for each
     shader: open its page, click the bookmark, and you run `boardmarked import --clipboard`.
  2. On the shader page: developer tools, tab Network, reload, request `shadertoy` (POST), copy its response. Then
     `boardmarked import --clipboard`.

  Both give all passes, inputs, author and license. Code copied from the editor is only the open tab.

A shader that was imported before keeps its scene as it is: the import says "already imported". `--replace` gets it
again and drops the user's changes, so ask before you use it.

Read the `note:` lines of the import: they name every input that was replaced. Keep `author`, `license` and `source` in
`scene.toml`. Without a notice a Shadertoy shader is CC BY-NC-SA 3.0: fine on this desktop, not in a product.

## Replace what a wallpaper does not have

The import leaves a stand-in that compiles. Improve it where the picture depends on it:

- **Sound** (`sound.png`, a still spectrum): replace the lookup, so that it moves without music:
  `float sound(float f) { return exp(-3.0 * f) * (0.5 + 0.5 * sin(iTime * (1.0 + 4.0 * f) + 20.0 * f)); }`
- **Mouse** (`iMouse` is always 0, which often means a camera in a corner): put a slow path in its place:
  `vec2 m = vec2(0.02 * iTime, 0.25 + 0.05 * sin(0.1 * iTime));` for `iMouse.xy / iResolution.xy`.
- **Cube map**: edit the colors in `standin_sky` in `common.glsl` to match the scene.
- **3D texture**: 2D noise answers; the shape differs a little, nothing to do.

## Make it cheap

Change one thing, `check`, keep it if it helped. In this order:

1. **Supersampling**: set `#define AA 2` to 1. Saves three quarters.
2. **Early exit** in the march loop: `if (d < 0.001 * t || t > far) break;`. Loops with a fixed count are the usual waste.
   After that, a lower step limit hardly matters.
3. **Second marches** (shadow, reflection, occlusion): 16 steps and a short range, or remove them.
4. **Less in the distance function**: it runs for every step. For repeated objects compute only the nearest ones
   (fold the space or take the cell of the point) instead of a loop over all. Keep arrays out of it: reading a
   global array in the loop made a test shader several times slower than computing the values again.
5. **Scale**: `boardmarked set scenes.ID.scale 0.5` draws a quarter of the pixels. Soft pictures lose nothing.
6. **Half-size buffer**, when a soft expensive part has sharp things on top: move the soft part to a pass with
   `target = "a"` and `scale = 0.5`, and read it in the image pass with `texture(iChannel0, fragCoord / iResolution.xy)`:

   ```toml
   [[pass]]
   target = "a"
   frag = "buffer-a.frag"
   scale = 0.5

   [[pass]]
   frag = "image.frag"
   channels = ["a"]
   ```

7. **Rate**: 30 fps is the default. Slow scenes look the same with `boardmarked set scenes.ID.fps 20`.

## Make it fit behind windows

Text and icons sit on top all day. At the end of `mainImage`, for a color `c`:

```glsl
c = mix(vec3(dot(c, vec3(0.2126, 0.7152, 0.0722))), c, param_saturation);
c *= param_brightness;
```

Start with saturation 0.6 and brightness 0.35 for a bright shader. Then slow it down without touching the code:
`boardmarked set scenes.ID.speed 0.3`. Remove flashes, fast cuts and text.

## Let the user adjust it

Turn the two or three constants that matter most into parameters. In `scene.toml`, before the first `[[pass]]`:

```toml
[params.brightness]
type = "float"          # also "int", "bool", "color" with default = "#7aa2f7"
default = 0.35
min = 0.05
max = 1.0
label = "Brightness"
```

The shaders read `param_brightness` (a color is a `vec3`). Try values with `boardmarked preview ID --param brightness=0.6`,
keep one with `boardmarked set scenes.ID.params.brightness 0.6`.

## Seamless loop

`iTime` starts again after `loop` seconds in `scene.toml`, by default after 4 hours. That jump is worth work only when the
user asks for a loop. Then choose the length, for example `loop = 120`, and let everything depend on
`float a = 6.2831853 * iTime / 120.0;`: use `sin(k * a)` and `cos(k * a)` with whole `k`, and move noise on a circle,
`noise(p + 2.0 * vec2(cos(a), sin(a)))`, instead of along a line. Check: the previews `--at 0` and `--at 119.97` look
the same.
