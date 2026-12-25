# Internals

Facts from outside that the code depends on and cannot show: what drivers and compositors do. The code has no comments,
so this is where to look when something seems pointless. Each entry starts with the name that you find in the code.

## Daemon

## Vulkan

## Terrain

## Shader engine

- `bottom_row_first`, `top_row_first`: WebGL stores a buffer with its bottom row first and shaders from there count on
  it. The screen of Vulkan starts at the top. So only a pass to the screen is flipped, together with `gl_FragCoord` and
  the sign of `dFdy`.
- `LARGEST_OFFSET_ALIGNMENT`: Vulkan does not allow a device to ask for more than 256 bytes.
- `LOOP_LIMIT`: a shader that runs for some seconds makes the driver reset the GPU (Xid 109 on NVIDIA), and the whole
  desktop stands still until then. Vulkan cannot interrupt a draw, so the loops of a shader count themselves.
- `passes_of_short_counting_loop`: a driver unrolls a short loop only when nothing inside of it is counted, so these are
  counted once, before they begin.
- `goes_into_fract`, `NO_CONTRACTION`: a driver may join a multiplication and an addition, which rounds once instead of
  twice, and it decides that anew at each place. Then `hash(i + 1.0)` in one pixel differs from `hash(i)` in the next, and
  `fract(sin(x) * 43758.5)` makes a visible seam of it.
- `bm_dot`: NVIDIA rounds the sum inside of `dot()` differently from place to place, also with `NO_CONTRACTION`. The
  same happens in `length()`, which stays as it is: its error is too small to see in usual noise.
- `bm_finish`: NaN in a color is black in WebGL, and undefined in Vulkan.
- `PATCH_VERSION`: is a part of the cache key. SPIR-V in the caches of users stays as it was until this number changes.
- `growing_widths`: the time of an unknown shader is only safe to find out in small steps, because a long draw stops the
  desktop. `expected_ms` needs two sizes: a part of the time, such as that of the vertices, does not grow with the picture.
- `scene_is_shipped`: compiled shaders in a scene from the internet could hold anything. Drivers do not check SPIR-V, and
  `patch_spirv` with its `LOOP_LIMIT` works only on what `glslc` wrote.
- `disarm_hidden_includes`: `glslc` always allows `#include`, also without the extension, and would open any file of the
  user. The preprocessor accepts comments and continued lines between and inside of the words of a directive, so the search
  knows them. It ignores whether a `#` is itself in a comment, where a space in its place changes nothing.
- `limit_glslc`: nested macros of a few lines need all memory of the machine. When memory is missing, `glslc` ends without
  any message. `posix_spawn` cannot set limits, so they come right after the start.
- `sigemptyset` in `start_glslc`: the daemon blocks SIGTERM, a child inherits that, and `systemctl stop` would wait for it.
- `wraps_around`: a counter in a shader has 32 bits and starts again at the other end, so such a loop may never end.
- `find_jump_around`: a thing that pops changes its block of pixels once, and hardly in the frames beside it. Something that
  moves fast or flickers changes it in the frames beside it too. The built-in scenes stay below 0.8 levels, one small ring
  that pops changes 1.2 to 2.3.
- `shares_of_the_loop`: authors divide a loop into whole numbers of cycles, so mistakes gather at its simple fractions.
- `first_device_that_draws`: Vulkan does not tell the name of the GPU of a `VkDevice`. It makes the same choice as `vk_open`
  without a display.
- `median_gpu_ms_at_full_clocks`: an idle GPU runs at a low clock, and needs some time under load to leave it.
- `check` draws in a child process, because a bad shader can crash the driver inside of the process.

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
- `lock_out_our_other_programs`: locks the directory of the config, because the file itself is replaced by every change. A
  file system that has no locks only loses the protection against our own programs. Editors do not know the lock, so
  `write_if` compares the file once more right before the rename.
- `MOST_DIRECTORIES`: somebody may name a home directory as a scene, and each directory costs a watch of inotify.
- `read_in_background`: a program that waits for a full pipe never ends. And `glslc`, which boardmarkedd starts, holds the
  pipes open after boardmarkedd is stopped, so nothing waits for them then.
- `COSTLY_TO_TRY_AGAIN`: a scene that is too slow, or that crashes the driver, would make the desktop slow at every start of
  the window. A fast failure, such as a missing `glslc`, costs nothing and may be over the next time.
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
- `mesa-vulkan-drivers` in `ci.yml`: its software driver is the only one there, and `tests/meson.build` finds it. The suite
  `gpu` does not run there.
- `ASAN_OPTIONS` in `ci.yml`: `check` and `render` leave their memory to the end of the process. The tests of the daemon do
  not pass the options on, so leaks of the daemon are found, and those of them that call `render` are left out there. So are
  the tests of memory: AddressSanitizer changes what they measure.
- `--no-suite lint` in `ci.yml`: the lint asks Git for the files, and the containers have no Git. It has a job of its own.

## Tests

- `anonymous_kb`: the NVIDIA driver maps files whose pages come and go, so the resident size of a process says nothing
  about a leak. Memory without a file does.
- `ENDLESS_LOOPS` do not end by themselves. Without `LOOP_LIMIT` they stop the GPU of the desktop that runs the test.
- `check.h` exists because `NDEBUG` removes `assert`.
- `desktop.c` is a compositor with only `wl_shm`: lavapipe then sends its pictures as shared memory, so a test reads the
  pixels of every frame. It uses the time of the kernel only to give up or to watch for frames that must not come.
- `take_frames_sent_earlier`: frames come on the Wayland socket and questions on that of Hyprland. The loop may see the
  question first, although the frame was sent before it.
- `release_callbacks`, `wl_buffer_send_release`: Mesa waits for a free buffer, so the fake compositor returns the old one with
  every new one.
- `put_lock_file_of_this_process`: the daemon finds Hyprland by the process that listens on the Wayland socket, which is the
  test itself. `INSTANCE` has the length of a real name, so that the paths are as close to the limit of a socket as there.
- `spawn_daemon` unblocks all signals: `wl_event_loop_add_signal` blocks `SIGCHLD`, and a child inherits that.
- `noticed`: the kernel queues the events of inotify before the call that causes them returns, so there is nothing to wait for.
- `LP_NUM_THREADS=0`: lavapipe then draws in the thread of its queue. For small pictures on a busy machine that is faster
  than waking up other threads.
- `SOFTWARE` in `scenes.py`: how fast a scene is depends on the load of the machine, so only the real GPU has to say that a
  scene is fast enough. There the tests run one after the other, because other processes would change the times.
- `AWAY_FROM_ANY_SYMMETRY`: some scenes look the same again after half of their loop.
- `without_leaks_at_exit`: `render` and `check` leave their memory to the end of the process.
- `let_nsight_attach` in `trace.sh`: Nsight attaches with an implicit layer, and the daemon turns those off.
- `SHOWS_A_LEAK` in `cover.py`: the NVIDIA driver fills its caches in the first part. A leak grows in every part.
