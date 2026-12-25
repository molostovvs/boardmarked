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
- `print` in the command: `println!` panics when the reader of a pipe, for example `head`, ends first.
- `follow_links`: `fs::canonicalize` fails for a link to a file that does not exist yet, as in a new dotfiles repository.
- `directory_of_the_user_alone`: the name of the temporary picture can be guessed. In `/tmp` another user could place a
  link under it.
- `DAEMON_ID_BYTES`: the daemon keeps the id of a scene in 64 bytes with the zero at the end.
- `ipc::TIMEOUT`: the daemon answers from its event loop, so within a frame. Longer means that it hangs.
- `man_page_from_markdown`: knows only the Markdown of `docs/config.md`: headings, paragraphs, lists, tables with two
  columns, code, bold words and links. A dot or a quote at the start of a line is a request to the formatter of man pages.
- `debug = "line-tables-only"`: enough for a backtrace, and it links much faster than full debug information.

## Packaging and CI

- `tools/cargo.py`: Ninja gets the sources from the `.d` files of cargo and starts cargo only after a change. A program
  that runs at the moment cannot be written, only replaced.
- `AssertEnvironment` in `boardmarked.service`: with a failed condition `systemctl start` succeeds. With a failed assertion
  it fails, and `boardmarked-gui` then starts the daemon itself.
- `Slice=background.slice` in `boardmarked.service`: when the processor is busy, everything else goes first.
- `NoNewPrivileges` and the lines after it: only settings that need no user namespace, because the service would not start
  where the kernel does not allow one. `MemoryDenyWriteExecute` would break graphics drivers, which write code at run time.
- `license` in `PKGBUILD`: HPND is for the layer shell protocol, OFL for the font of the window. The licenses of the crates
  are in `RUST-LICENSES`.
- `libxkbcommon` in `PKGBUILD`: `boardmarked-gui` loads it at run time, so `ldd` and `namcap` do not see it.
- `sha256sums` in `PKGBUILD`: `updpkgsums` writes the sum once the release exists.
- `check` in `PKGBUILD`: names the tests that work without a graphics card. `scenes` skips what needs one.
- `mesa-vulkan-drivers` in `ci.yml`: its software driver is the only one there. `cycle terrain` takes minutes with it.
- `ASAN_OPTIONS` in `ci.yml`: `check` and `render` leave their memory to the end of the process. The `cycle` tests find what
  grows, but AddressSanitizer changes what they measure.

## Tests
