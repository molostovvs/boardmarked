# Configuration

`$XDG_CONFIG_HOME/boardmarked/config.toml`, usually `~/.config/boardmarked/config.toml`.

This file is the only place where settings live. The app, the `boardmarked` command and the MCP server edit it and
keep your comments. boardmarked applies every change as soon as the file is saved. A file with an error changes
nothing: the previous settings stay, and `boardmarked status` shows the error with its line.

Every key is optional. Without a file you get this:

```toml
scene = "terrain"      # what to show: a scene, a list of scenes, or "all"
every = "30m"          # with more than one scene: time on screen before the next one, "0" to change only by hand
shuffle = false        # with more than one scene: random order
fps = 30               # frames per second, 0 for a still picture
pause = "covered"      # stop drawing when: "covered" any window is on the workspace, "fullscreen", or "never"
theme = "auto"         # "dark", "light", or "auto" to follow the desktop
```

The window of boardmarked itself does not count as `"covered"` while it is the only one on its workspace.

boardmarked follows symlinks, so the file can live in a dotfiles repository.

`fps` is optional here in a second way: when it is not set, each scene uses the rate its author chose.

## One scene

```toml
[scenes.orbits]
fps = 60
speed = 0.5            # 1 is the speed the author chose
scale = 0.75           # drawing resolution, 0.1 to 1. Lower is cheaper and softer

[scenes.orbits.params] # what a scene offers: `boardmarked show orbits`
color = "#7aa2f7"
count = 12
```

A parameter can have one value for the dark and one for the light theme. `boardmarked show orbits` names these. `params` has
the values for the dark theme, `light_params` the values for the light one:

```toml
[scenes.orbits.light_params]
color = "#2e4a8f"
```

A parameter without two values stands in `params` and applies to both themes. In `light_params` it is an error.

## Light and dark

With `theme = "auto"` boardmarked asks the desktop portal which theme the desktop prefers (`color-scheme` of
`org.freedesktop.appearance`) and follows every change at once, also with the window of boardmarked. Without an answer it is
dark. A scene that was made only for the dark stays as it is.

## One monitor

The name comes from `hyprctl monitors`, `swaymsg -t get_outputs` or `boardmarked status`.

```toml
[outputs.DP-1]
scene = "orbits"       # also: every, shuffle, fps, pause

[outputs.HDMI-A-1]
enabled = false        # leave this monitor to another wallpaper program
```

## When it stops

A stopped wallpaper keeps its last picture, uses no GPU time and frees its images. Only buffers that a scene needs for
its next frame stay in video memory. Animation time and `every` stand still. Each monitor stops on its own. When it is
`"covered"` or `"fullscreen"` depends on the compositor:

- On Hyprland every window covers the wallpaper, when it is on the workspace that the monitor shows or on an open special
  workspace. `"fullscreen"` also counts a maximized window.
- On KDE Plasma 6.1 and later, windows cover the wallpaper when they hide nine tenths of the monitor together, or when one
  is maximized or fullscreen. Only the current virtual desktop and activity count. `"fullscreen"` also counts a maximized
  window.
- Other compositors, for example niri and Sway, do not tell which windows are open, but they ask for fewer frames or none
  when windows hide the wallpaper completely. Then it stops, whatever `pause` says.

On every compositor it stops on a monitor that is off.

A change of a setting draws one frame also on a stopped wallpaper, so that you see it between the windows.

## Which setting wins

For `fps`: the monitor, then the scene's table, then the top level, then the scene's author, then 30.
For the other keys: the monitor, then the top level, then the default.

## Values

| Key | Values |
|---|---|
| `scene` | a scene id, a list of ids, `"all"`, or an absolute path to a scene directory |
| `every` | a whole number with `s`, `m` or `h`, for example `"90s"`; `"0"` |
| `fps` | 0 to 240, and never more than the monitor shows |
| `speed` | 0 to 16 |
| `scale` | 0.1 to 1 |
| `theme` | `"auto"`, `"dark"` or `"light"` |
| `params`, `light_params` | numbers, `true`/`false`, or a color as `"#rrggbb"`, in the ranges that the scene declares |

A key or a value that is not in this document is an error. A scene that is missing or broken is not: the monitor keeps
the scene it shows, a list goes on with the next scene, and `boardmarked status` shows the error with the monitor. A
parameter that the scene does not have, or a value outside of its range, changes nothing else either: the scene uses its
default for it, and `boardmarked status` shows the error with the monitor that shows the scene.
