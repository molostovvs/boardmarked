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
- `growing_widths`: few pixels do not fill the GPU, so a small picture looks slower per pixel than a large one. And the
  time of an unknown shader is only safe to find out in small steps, because a long draw stops the desktop.
- `median_gpu_ms_at_full_clocks`: an idle GPU runs at a low clock, and needs some time under load to leave it.
- `check` draws in a child process, because a bad shader can crash the driver inside of the process.

## Rust programs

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
- `NoNewPrivileges` and the lines after it: only settings that need no user namespace, because the service would not start
  where the kernel does not allow one. `MemoryDenyWriteExecute` would break graphics drivers, which write code at run time.
- `license` in `PKGBUILD`: HPND is for the layer shell protocol, OFL for the font of the window. The licenses of the crates
  are in `RUST-LICENSES`.
- `libxkbcommon` in `PKGBUILD`: `boardmarked-gui` loads it at run time, so `ldd` and `namcap` do not see it.
- `sha256sums` in `PKGBUILD`: `updpkgsums` writes the sum once the release exists.
- `check` in `PKGBUILD`: names the tests that work without a graphics card. `scenes` skips what needs one.
- `mesa-vulkan-drivers` in `ci.yml`: its software driver is the only one there. The `cycle` tests are left out, run them on
  a graphics card: the heap of the software driver moves by up to 1 MB in 60 cycles without a trend, more than the limit of
  these tests, and AddressSanitizer changes what they measure. `cycle terrain` would also take minutes.
- `ASAN_OPTIONS` in `ci.yml`: `check` and `render` leave their memory to the end of the process.

## Tests

- `anonymous_kb`: the NVIDIA driver maps files whose pages come and go, so the resident size of a process says nothing
  about a leak. Memory without a file does.
- `ENDLESS_LOOPS` do not end by themselves. Without `LOOP_LIMIT` they stop the GPU of the desktop that runs the test.
