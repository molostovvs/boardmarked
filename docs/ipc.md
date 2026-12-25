# Socket

The daemon listens on `$XDG_RUNTIME_DIR/boardmarked.sock` (Unix stream socket). A request is one line of text, the
answer is one line of JSON, then the daemon closes the connection. Settings are not on the socket: write them to the
[config file](config.md).

| Request | Effect |
|---|---|
| `status` | nothing |
| `next [OUTPUT]`, `previous [OUTPUT]` | changes the scene, when the config names more than one |
| `show SCENE [OUTPUT]` | changes to this scene, when the config names it |
| `pause`, `resume` | stops and starts drawing until the next `resume` or restart |
| `reload` | reads the config and the scenes again |
| `quit` | ends the daemon |
| `watch` | nothing, but the connection stays open and every change of the status sends it again |

Every request answers with the status after the request, or with `{"error": "unknown request: foo"}`.

```json
{
  "version": "0.1.0",
  "pid": 4242,
  "config": "/home/me/.config/boardmarked/config.toml",
  "error": null,
  "outputs": [
    {
      "name": "DP-1",
      "width": 3440, "height": 1440, "refresh": 144.0,
      "scene": "orbits",
      "state": "running",
      "fps": 30.0,
      "scale": 1.0,
      "gpu_ms": 0.31,
      "error": null
    }
  ]
}
```

`error` at the top is the error of the config file, as `line 3: unknown key "sceen"`. An output's `error` is the
error of its scene, as `orbits/image.frag:12: 'foo' : undeclared identifier`.
`state` is `running`, `covered`, `paused` (by request), `still` (`fps = 0`) or `disabled`.
`gpu_ms` is the GPU time of a recent frame, `null` before the first one. For `watch`, only a clear
change of the GPU time counts, more than a quarter and 0.05 ms, at most once a second.
