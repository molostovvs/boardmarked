# boardmarked

Animated wallpapers for Hyprland and other Wayland compositors, so cheap that you can leave them on.

![terrain](docs/images/terrain.webp)

| | | |
|---|---|---|
| ![aurora](docs/images/aurora.webp) aurora | ![contours](docs/images/contours.webp) contours | ![drift](docs/images/drift.webp) drift |
| ![globe](docs/images/globe.webp) globe | ![harmonograph](docs/images/harmonograph.webp) harmonograph | ![knot](docs/images/knot.webp) knot |
| ![lattice](docs/images/lattice.webp) lattice | ![polyhedra](docs/images/polyhedra.webp) polyhedra | ![rain](docs/images/rain.webp) rain |

These clips are small copies, `aurora` at three times its speed. The wallpaper itself is not a video: the GPU draws every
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

The other scenes take 0.04 to 0.5 ms. On Hyprland the wallpaper stops as soon as a window covers it, and goes on where it
stopped. `boardmarked check SCENE` measures a scene on your machine.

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

![The window with ten scenes and the settings of one](docs/images/window.png)

The same from a terminal:

```sh
boardmarked use rain
boardmarked use all
boardmarked set every 20m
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
