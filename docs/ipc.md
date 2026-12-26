# Socket

The daemon listens on `$XDG_RUNTIME_DIR/boardmarked.sock` (Unix stream socket). A request is one line of text, the
answer is one line of JSON, then the daemon closes the connection. Settings are not on the socket: write them to the
[config file](config.md).

| Request | Effect |
|---|---|
| `status` | nothing |
| `next [OUTPUT]`, `previous [OUTPUT]` | changes the scene, when the config names more than one |
| `show SCENE [OUTPUT]` | reads the config again and changes to this scene, when the config names it |
| `pause`, `resume` | stops and starts drawing until the next `resume` or restart |
| `reload` | reads the config again, and opens a scene again when its files changed, when it failed or after a crash |
| `quit` | ends the daemon |
| `watch` | the connection stays open and every change of the status sends it again |

Every request answers with the status after the request, or with `{"error": "unknown request: foo"}`. `next`,
`previous`, `show` and `reload` answer when the new scene is on the screen or has failed, but after 4 seconds at the
latest. A client has 5 seconds to send its request. No `reload` is needed after a change of a file: every answer knows
the files that were saved before its request.

While a program watches, its window with the title `boardmarked` does not cover the wallpaper when it is alone on a
workspace of Hyprland, so that the user sees what the settings do. That ends with the connection.

```json
{
  "version": "1.0.0",
  "pid": 4242,
  "config": "/home/me/.config/boardmarked/config.toml",
  "error": null,
  "theme": "dark",
  "outputs": [
    {
      "name": "DP-1",
      "width": 3440, "height": 1440, "refresh": 144.0,
      "scene": "orbits",
      "state": "running",
      "fps": 30.0,
      "scale": 1.0,
      "gpu_ms": 0.31,
      "gpu_ms_p50": 0.3, "gpu_ms_p95": 0.36, "gpu_ms_max": 0.52,
      "error": null
    }
  ]
}
```

`theme` is `dark` or `light`, also when the config says `auto`.
`error` at the top is the error of the config file, as `line 3: unknown key "sceen"`. An output's `error` is the
error of the scene that it should show, as `orbits/image.frag:12: 'foo' : undeclared identifier`, with a line for each
error. When the scene is on the screen, `error` can name a wrong parameter of it in the config, as `config.toml: line 4:
scene "orbits" has no parameter "tone"`. It also says when the GPU has no memory left for the wallpaper: then the last
picture stays, and the daemon tries again every 5 seconds.
`scene` is the scene that the output shows, with the name from the config: an id or an absolute path.
`width` and `height` are pixels, after the rotation of the monitor.
`state` is `running`, `covered`, `paused` (by request), `still` (`fps = 0`) or `disabled`.
`gpu_ms` is the GPU time of a recent frame, `null` before the first one. At low rates the GPU lowers its clock, so the
same scene takes longer than at full load. For `watch`, only a clear change of it counts: more than 0.1 ms and a
quarter, at most once in three seconds.
`gpu_ms_p50`, `gpu_ms_p95` and `gpu_ms_max` are the median, the 95th percentile and the maximum of the last 64 measured
frames of this scene at this size. One of 64 frames is measured, so at 30 fps they tell about the last two minutes, and a
single slow frame can be missed. They leave out the first frame after a pause, which also draws the `still` passes, and are
`null` until the second frame.
`scene`, `fps`, `scale` and the GPU times are `null` while no scene is on the output.

## After a crash

When the daemon or the graphics driver crashes or fails, the scenes that were on the screen are not opened again until a
file of the scene changes or a `reload` arrives. The `boardmarked` command sends one when a change leaves the config as it
is, so `boardmarked use SCENE` tries the scene again. `error` says so, and `terrain` takes their place.
