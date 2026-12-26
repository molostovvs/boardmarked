# boardmarked

Animated wallpapers for Hyprland and other Wayland compositors, so cheap that you can leave them on.

<p align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/aurora-light.webp"><img alt="aurora" src="docs/images/aurora-dark.webp"></picture><br>aurora</p>

<p align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/cloud-sea-light.webp"><img alt="cloud-sea" src="docs/images/cloud-sea-dark.webp"></picture><br>cloud-sea</p>

<table>
<tr>
<td align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/black-hole-light.webp"><img alt="black-hole" src="docs/images/black-hole-dark.webp"></picture><br>black-hole</td>
<td align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/contours-light.webp"><img alt="contours" src="docs/images/contours-dark.webp"></picture><br>contours</td>
<td align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/drift-light.webp"><img alt="drift" src="docs/images/drift-dark.webp"></picture><br>drift</td>
</tr>
<tr>
<td align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/frost-light.webp"><img alt="frost" src="docs/images/frost-dark.webp"></picture><br>frost</td>
<td align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/galaxy-light.webp"><img alt="galaxy" src="docs/images/galaxy-dark.webp"></picture><br>galaxy</td>
<td align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/globe-light.webp"><img alt="globe" src="docs/images/globe-dark.webp"></picture><br>globe</td>
</tr>
<tr>
<td align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/harmonograph-light.webp"><img alt="harmonograph" src="docs/images/harmonograph-dark.webp"></picture><br>harmonograph</td>
<td align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/jellyfish-light.webp"><img alt="jellyfish" src="docs/images/jellyfish-dark.webp"></picture><br>jellyfish</td>
<td align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/knot-light.webp"><img alt="knot" src="docs/images/knot-dark.webp"></picture><br>knot</td>
</tr>
<tr>
<td align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/koi-light.webp"><img alt="koi" src="docs/images/koi-dark.webp"></picture><br>koi</td>
<td align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/leaf-shadows-light.webp"><img alt="leaf-shadows" src="docs/images/leaf-shadows-dark.webp"></picture><br>leaf-shadows</td>
<td align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/meadow-light.webp"><img alt="meadow" src="docs/images/meadow-dark.webp"></picture><br>meadow</td>
</tr>
<tr>
<td align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/night-train-light.webp"><img alt="night-train" src="docs/images/night-train-dark.webp"></picture><br>night-train</td>
<td align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/ocean-light.webp"><img alt="ocean" src="docs/images/ocean-dark.webp"></picture><br>ocean</td>
<td align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/pendulums-light.webp"><img alt="pendulums" src="docs/images/pendulums-dark.webp"></picture><br>pendulums</td>
</tr>
<tr>
<td align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/polyhedra-light.webp"><img alt="polyhedra" src="docs/images/polyhedra-dark.webp"></picture><br>polyhedra</td>
<td align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/rain-light.webp"><img alt="rain" src="docs/images/rain-dark.webp"></picture><br>rain</td>
<td align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/sand-figures-light.webp"><img alt="sand-figures" src="docs/images/sand-figures-dark.webp"></picture><br>sand-figures</td>
</tr>
<tr>
<td align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/saturn-light.webp"><img alt="saturn" src="docs/images/saturn-dark.webp"></picture><br>saturn</td>
<td align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/snowfall-light.webp"><img alt="snowfall" src="docs/images/snowfall-dark.webp"></picture><br>snowfall</td>
<td align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/solar-system-light.webp"><img alt="solar-system" src="docs/images/solar-system-dark.webp"></picture><br>solar-system</td>
</tr>
<tr>
<td align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/starlings-light.webp"><img alt="starlings" src="docs/images/starlings-dark.webp"></picture><br>starlings</td>
<td align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/terrain-light.webp"><img alt="terrain" src="docs/images/terrain-dark.webp"></picture><br>terrain</td>
<td align="center"><picture><source media="(prefers-color-scheme: light)" srcset="docs/images/watch-light.webp"><img alt="watch" src="docs/images/watch-dark.webp"></picture><br>watch</td>
</tr>
</table>

Every scene has a dark and a light picture and follows the theme of your desktop: you see the ones for the theme that GitHub
shows you. The clips are small copies, some faster than the scene. The wallpaper itself is not a video: the GPU draws every
frame at the resolution of your monitor.

## Cost

Measured on an RTX 3070 Ti at 3440x1440 with `terrain` at 30 fps:

| | on screen | behind a window |
|---|---|---|
| GPU time per frame | 0.12 ms, or 0.5 ms at the low clock of an idle GPU | nothing is drawn |
| extra power | 1.5 W | not measurable |
| video memory | 54 MiB | 7 MiB |
| CPU, of one core | 1.6 % | 0.02 % |
| RAM (PSS) | 32 MB | 32 MB |

The other scenes take 0.03 to 1 ms. On Hyprland the wallpaper stops as soon as a window covers it, and goes on where it
stopped. `boardmarked check SCENE` measures a scene on your machine.

The RAM is that of a fresh start. After a tour through all scenes it is 40 to 70 MB, because the driver of NVIDIA keeps a
part of what it needed to compile them. Tools that show the resident size (RSS) count about 135 MB more: the libraries of
the driver, which all programs share.

## Install

You need a Vulkan 1.3 driver and a compositor with `wlr-layer-shell`. Hyprland is the one it is tested on; Sway, river, niri
and KDE Plasma have the protocol too. GNOME does not.

```sh
git clone https://github.com/molostovvs/boardmarked && cd boardmarked
meson setup build --buildtype=release
meson install -C build
systemctl --user daemon-reload
systemctl --user enable --now boardmarked
```

To build: `meson`, `cargo`, `shaderc`, `vulkan-headers`, `wayland`, `wayland-protocols`, `libxkbcommon`. Keep `shaderc`: it
compiles your own scenes.

## Use

`boardmarked-gui` shows all scenes and settings:

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/window-light.webp"><img alt="The window with the scenes and the settings of one" src="docs/images/window-dark.webp"></picture>

The same from a terminal:

```sh
boardmarked use rain
boardmarked use all
boardmarked set every 20m
boardmarked set theme dark
boardmarked next
```

Everything lives in `~/.config/boardmarked/config.toml`, and a change applies as soon as you save it.
[docs/config.md](docs/config.md) has every key.

## Make your own

Ask your coding agent. It gets a guide, the compiler, a cost meter and pictures of what it made:

```sh
claude mcp add --scope user boardmarked -- boardmarked mcp
```

> Make me a wallpaper with slow northern lights over a dark horizon.

> Port this shader to boardmarked and make it cheap: …

Any other agent works too: tell it to run `boardmarked guide`. A scene that is on your desktop changes while the agent edits
it. By hand it is a directory with a `scene.toml` and GLSL files: [docs/scenes.md](docs/scenes.md).

## License

Copyright 2026 boardmarked contributors. boardmarked is free software under the [GNU AGPL](LICENSE), version 3 or later: use,
change and share it, but whoever passes on a changed version has to give its source under the same license.

The scenes that come with it have the same license. A scene that you write yourself is yours, and a shader that you port keeps
the license of its author.
