# Internals

Facts from outside that the code depends on and cannot show: what drivers and compositors do. The code has no comments,
so this is where to look when something seems pointless. Each entry starts with the name that you find in the code.

## Daemon

## Vulkan

## Terrain

## Shader engine

## Rust programs

- `tiny-skia`, a feature of `iced` in `boardmarked-gui/Cargo.toml`: the window draws in software because it is still most
  of the time. With `wgpu` the same window took 89 MB instead of 18 MB, its first frame came after 260 ms instead of
  26 ms, and dragging a slider for 2 s cost 889 ms of CPU time instead of 313 ms.
- `Crisp`, `px`: tiny-skia blurs a line that lies between two pixels. So one unit of iced is one pixel of the screen
  (`scale_factor` in `main.rs` cancels the scale of the compositor), and every widget starts and ends at a whole pixel.
- `pictures::scale`: tiny-skia places a picture that it has to scale up to a pixel beside its frame, and draws it slower
  and rougher than one that already has the right size.
- `Effect::MeasureWindow`: after a change of the scale, iced 0.14 converts the size in `Resized` by the scale from before.
  Only a question for the size gets the right one.
- `OneThread`: the thread pool of iced starts one thread for each core, for the few streams that this window has.
- `started_once`: iced asks for a start function that could run again, but calls it once.
- `only_settings` in `hypr_cover`: Hyprland tells for a workspace only the title of its last window, so the title of the
  window is fixed, and the daemon believes it only while a program watches on the socket.
- `disk::watch`: inotify can watch only what exists, so the directories are created first. Watching their parents would
  wake the window up for the files of other programs. Hidden files are the unfinished ones of editors.
- `daemon::start` writes the output of the daemon to `boardmarkedd.log` in the cache directory. With a pipe that nobody
  reads after the start, the daemon would stop at the write that fills it.
- `trash::put` follows <https://specifications.freedesktop.org/trash-spec/>: creating the `.trashinfo` file reserves the
  name, and the date is local time, which the standard library does not know, so `date` gives it.
- Files cannot be dropped on the window: winit 0.30 has no drag and drop on Wayland.
- Hyprland pings every window each 1.5 s, which wakes the window up without drawing. Compositors without pings let it
  sleep.

## Tests

## Service

- `AssertEnvironment=WAYLAND_DISPLAY`: with a condition instead of an assertion, `systemctl start` would succeed without
  starting anything, and `boardmarked-gui` would not start the daemon itself.
- `Slice=background.slice`: when the processor is busy, everything else goes first.
- The sandbox has only settings that need no user namespace: where a kernel does not allow one, the service would not
  start. `MemoryDenyWriteExecute` is missing because graphics drivers write their code at run time.
